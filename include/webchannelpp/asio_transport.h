/*
 * This file is part of WebChannel++.
 * Copyright (C) 2018 - 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#ifndef ASIO_TRANSPORT_H
#define ASIO_TRANSPORT_H

#include <array>
#include <functional>
#include <iostream>
#include <string>
#include <utility>

#include <asio.hpp>

#include "qwebchannel_fwd.h"

namespace WebChannelPP
{

/// @brief A transport over a connected TCP socket of the standalone asio
///        library. Each message is one line of JSON.
///
/// Reading starts when the channel registers its message handler. The
/// handler runs in the thread that runs the io_context of the socket.
/// send() writes synchronously.
///
/// The transport must outlive its pending reads: close the socket and let
/// the io_context finish them before the transport goes away.
template<class Json = nlohmann::json>
class BasicAsioTransport : public BasicTransport<Json>
{
public:
    using message_handler = typename BasicTransport<Json>::message_handler;
    using close_handler = std::function<void()>;

    explicit BasicAsioTransport(asio::ip::tcp::socket &socket)
        : m_socket(socket)
    {
    }

    void send(const Json &message) override
    {
        const std::string line = message.dump() + "\n";
        asio::write(m_socket, asio::buffer(line));
    }

    void register_message_handler(message_handler handler) override
    {
        m_handler = std::move(handler);
        if (!m_reading) {
            m_reading = true;
            read_more();
        }
    }

    /// @brief Sets @p handler to run when the connection closes or fails.
    ///        Pass it on to BasicQWebChannel::connection_closed().
    void set_close_handler(close_handler handler)
    {
        m_closeHandler = std::move(handler);
    }

private:
    void read_more()
    {
        m_socket.async_read_some(
            asio::buffer(m_chunk),
            [this](const asio::error_code &error, std::size_t bytes) {
                on_read(error, bytes);
            });
    }

    void on_read(const asio::error_code &error, std::size_t bytes)
    {
        if (error) {
            m_reading = false;
            m_closed = true;
        } else {
            m_buffer.append(m_chunk.data(), bytes);
            // Read on before the handler gets a message: it may throw
            read_more();
        }
        process_messages();
    }

    /// Hands out the complete messages, then reports a close. If the
    /// handler throws, the rest follows in a later handler of the
    /// io_context.
    void process_messages()
    {
        std::string::size_type end = m_buffer.find('\n');
        while (end != std::string::npos) {
            const std::string line = m_buffer.substr(0, end);
            m_buffer.erase(0, end + 1);

            const Json message = Json::parse(line, nullptr, false);
            if (message.is_discarded()) {
                std::cerr << "Invalid JSON received: " << line << std::endl;
            } else if (m_handler) {
                try {
                    m_handler(message);
                } catch (...) {
                    asio::post(m_socket.get_executor(),
                               [this]() { process_messages(); });
                    throw;
                }
            }
            end = m_buffer.find('\n');
        }

        if (m_closed && m_closeHandler) {
            const close_handler handler = std::move(m_closeHandler);
            m_closeHandler = nullptr;
            handler();
        }
    }

    asio::ip::tcp::socket &m_socket;
    std::array<char, 4096> m_chunk {};
    std::string m_buffer;
    message_handler m_handler;
    close_handler m_closeHandler;
    bool m_reading = false;
    bool m_closed = false;
};

using AsioTransport = BasicAsioTransport<>;

}

#endif // ASIO_TRANSPORT_H
