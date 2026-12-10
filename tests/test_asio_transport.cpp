/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <webchannelpp/asio_transport.h>

#include <doctest/doctest.h>

#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

using namespace Fixture;
using WebChannelPP::AsioTransport;

namespace {

/// Guards the test against a hang; the test never waits this long
constexpr std::chrono::seconds Deadline(10);

/// A WebChannel server that answers init and method calls, one JSON
/// message per line
class LineServer
{
public:
    explicit LineServer(asio::io_context &io)
        : m_acceptor(io, { asio::ip::make_address("127.0.0.1"), 0 }),
          m_socket(io)
    {
        m_acceptor.async_accept(m_socket, [this](const asio::error_code &e) {
            if (!e) {
                readLine();
            }
        });
    }

    asio::ip::tcp::endpoint endpoint() const
    {
        return m_acceptor.local_endpoint();
    }

    /// Closes the connection to the client
    void close()
    {
        m_socket.close();
        m_acceptor.close();
    }

private:
    void readLine()
    {
        asio::async_read_until(
            m_socket, asio::dynamic_buffer(m_buffer), '\n',
            [this](const asio::error_code &e, std::size_t length) {
                if (e) {
                    return;
                }
                const json msg = json::parse(m_buffer.substr(0, length));
                m_buffer.erase(0, length);
                answer(msg);
                readLine();
            });
    }

    void answer(const json &msg)
    {
        json data;
        if (msg["type"] == MsgType::Init) {
            data = { { "chatserver", chatserver() } };
        } else if (msg["type"] == MsgType::InvokeMethod) {
            data = "called " + msg["method"].dump() + " with "
                + msg["args"].dump();
        } else {
            return;
        }
        asio::write(m_socket,
                    asio::buffer(response(msg["id"], data).dump() + "\n"));
    }

    asio::ip::tcp::acceptor m_acceptor;
    asio::ip::tcp::socket m_socket;
    std::string m_buffer;
};

/// A server that sends @p messages in one write and closes the connection
class BatchServer
{
public:
    BatchServer(asio::io_context &io, const std::vector<json> &messages)
        : m_acceptor(io, { asio::ip::make_address("127.0.0.1"), 0 }),
          m_socket(io)
    {
        for (const json &message : messages) {
            m_lines += message.dump() + "\n";
        }
        m_acceptor.async_accept(m_socket, [this](const asio::error_code &e) {
            if (!e) {
                asio::write(m_socket, asio::buffer(m_lines));
                m_socket.close();
            }
        });
    }

    asio::ip::tcp::endpoint endpoint() const
    {
        return m_acceptor.local_endpoint();
    }

private:
    asio::ip::tcp::acceptor m_acceptor;
    asio::ip::tcp::socket m_socket;
    std::string m_lines;
};

} // namespace

/**
 * @scenario A channel over a TCP connection
 * @given A WebChannel server on a local TCP port, and a channel connected
 *        to it through AsioTransport
 * @when  The channel initializes, calls a method, and the server closes the
 *        connection
 * @then  The objects and the result arrive, and the channel is closed
 */
TEST_CASE("a channel over a TCP connection")
{
    // GIVEN: A server and a connected channel.
    asio::io_context io;
    LineServer server(io);
    asio::ip::tcp::socket socket(io);
    socket.connect(server.endpoint());
    AsioTransport transport(socket);
    std::vector<json> userLists;
    std::vector<json> results;

    // WHEN: The channel initializes, calls login("bob"), and the server
    // closes the connection after the response.
    QWebChannel channel(transport, [&](QWebChannel *ch) {
        QObject *chatserver = ch->object("chatserver");
        userLists.push_back(chatserver->property("userList").json());
        chatserver->invoke("login", { "bob" }, [&](const json &result) {
            results.push_back(result);
            server.close();
        });
    });
    transport.set_close_handler([&]() {
        channel.connection_closed();
        socket.close();
    });
    io.run_for(Deadline);

    // THEN: Everything arrived, and the channel knows the connection closed.
    CHECK(userLists == std::vector<json> { json { "alice" } });
    CHECK(results
          == std::vector<json> { "called " + std::to_string(LoginIndex)
                                 + " with [\"bob\"]" });
    CHECK(channel.closed());
}

/**
 * @scenario A message handler throws
 * @given A server that sends two messages in one write and closes the
 *        connection, and a message handler that always throws
 * @when  The io_context runs again after each exception
 * @then  Both messages arrive, and the close handler runs
 */
TEST_CASE("the transport reads on after a message handler throws")
{
    // GIVEN: A server with two messages, and a handler that throws.
    asio::io_context io;
    const std::vector<json> sent { { { "message", 1 } },
                                   { { "message", 2 } } };
    BatchServer server(io, sent);
    asio::ip::tcp::socket socket(io);
    socket.connect(server.endpoint());
    AsioTransport transport(socket);
    std::vector<json> received;
    bool closed = false;
    transport.set_close_handler([&]() { closed = true; });

    // WHEN: Each message throws out of the io_context, which runs again.
    transport.register_message_handler([&](const json &message) {
        received.push_back(message);
        throw std::runtime_error("handler failed");
    });
    CHECK_THROWS_AS(io.run_for(Deadline), std::runtime_error);
    io.restart();
    CHECK_THROWS_AS(io.run_for(Deadline), std::runtime_error);
    io.restart();
    io.run_for(Deadline);

    // THEN: Both messages arrived, and the transport reported the close.
    CHECK(received == sent);
    CHECK(closed);
}
