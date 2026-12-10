/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#ifndef WEBCHANNELPP_TESTS_FIXTURE_H
#define WEBCHANNELPP_TESTS_FIXTURE_H

#include <webchannelpp/qwebchannelpp.h>

#include <memory>
#include <stdexcept>
#include <vector>

namespace Fixture {

using json = nlohmann::json;
using WebChannelPP::QObject;
using WebChannelPP::QWebChannel;
using MsgType = WebChannelPP::BasicQWebChannelMessageTypes;

/// The object of the chat server example of QtWebChannel
inline json chatserver()
{
    return json::parse(R"({
        "methods": [["login", 3], ["sendMessage", 4]],
        "properties": [[0, "userList", [1, 7], ["alice"]]],
        "signals": [["newMessage", 5], ["destroyed", 6]],
        "enums": {"Color": {"Red": 1, "Green": 2}}
    })");
}

constexpr int LoginIndex = 3;
constexpr int UserListIndex = 0;
constexpr int NewMessageIndex = 5;
constexpr int DestroyedIndex = 6;
constexpr int UserListChangedIndex = 7;

/// Object data whose property lacks its notify signal and its value
inline json malformedObject()
{
    json data = chatserver();
    data["properties"] =
        json::array({ json::array({ UserListIndex, "userList" }) });
    return data;
}

/// A transport that keeps what the channel sends
class FakeTransport : public WebChannelPP::Transport
{
public:
    std::vector<json> messages;
    message_handler handler;
    bool failing = false;

    void send(const json &message) override
    {
        messages.push_back(message);
        if (failing) {
            throw std::runtime_error("send failed");
        }
    }

    void register_message_handler(message_handler h) override
    {
        handler = std::move(h);
    }

    /// Hands @p message to the channel, as if the server sent it
    void receive(const json &message) { handler(message); }

    /// The last message of @p type that the channel sent
    json last(MsgType type) const
    {
        for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
            if ((*it)["type"] == type) {
                return *it;
            }
        }
        return json();
    }

    /// How many messages of @p type the channel sent
    size_t count(MsgType type) const
    {
        size_t n = 0;
        for (const json &message : messages) {
            if (message["type"] == type) {
                ++n;
            }
        }
        return n;
    }
};

inline json response(const json &id, const json &data)
{
    return { { "type", MsgType::Response }, { "id", id }, { "data", data } };
}

inline json signal(const std::string &object, int index,
                   const json &args = json::array())
{
    return { { "type", MsgType::QSignal }, { "object", object },
             { "signal", index }, { "args", args } };
}

inline json propertyUpdate(const std::string &object, const json &signals,
                           const json &properties)
{
    return { { "type", MsgType::PropertyUpdate },
             { "data", { { { "object", object },
                           { "signals", signals },
                           { "properties", properties } } } } };
}

/// The data of an object that a response or property creates on the fly
inline json wrappedObject(const std::string &id)
{
    return { { "__QObject*__", true }, { "id", id }, { "data", chatserver() } };
}

/// A channel with its transport, before the init response
struct PendingChannel
{
    FakeTransport transport;
    std::unique_ptr<QWebChannel> channel;

    explicit PendingChannel(
        QWebChannel::InitCallbackHandler initCallback = nullptr)
        : channel(new QWebChannel(transport, std::move(initCallback)))
    {
    }

    /// Answers the init request with @p objects
    void initialize(const json &objects)
    {
        transport.receive(response(transport.messages.at(0)["id"], objects));
    }
};

/// A channel that has received its objects
struct Channel : PendingChannel
{
    explicit Channel(const json &objects = { { "chatserver", chatserver() } })
    {
        initialize(objects);
    }

    QObject *object(const std::string &name) const
    {
        return channel->object(name);
    }

    /// Lets a method call return the new object @p id
    QObject *receiveObject(const std::string &id)
    {
        object("chatserver")->invoke("login", {}, [](const json &) {});
        transport.receive(response(transport.last(MsgType::InvokeMethod)["id"],
                                   wrappedObject(id)));
        return object(id);
    }

    /// Answers the last method call with @p data
    void answerLastCall(const json &data)
    {
        transport.receive(
            response(transport.last(MsgType::InvokeMethod)["id"], data));
    }
};

} // namespace Fixture

#endif // WEBCHANNELPP_TESTS_FIXTURE_H
