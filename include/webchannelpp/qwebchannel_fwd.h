/*
 * This file is part of WebChannel++.
 * Copyright (C) 2016 - 2018, Menlo Systems GmbH
 * Copyright (C) 2016 The Qt Company Ltd.
 * Copyright (C) 2016 Klarälvdalens Datakonsult AB, a KDAB Group company
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#ifndef QWEBCHANNEL_FWD_H
#define QWEBCHANNEL_FWD_H

#include <functional>
#include <iostream>
#include <map>

#ifndef WEBCHANNELPP_USE_GLOBAL_JSON
#include "nlohmann/json.hpp"
#else
#include <nlohmann/json.hpp>
#endif

namespace WebChannelPP
{

namespace detail
{
/// The member @p key of @p object, or nullptr if there is none
template<class Json>
const Json *member(const Json &object, const typename Json::string_t &key)
{
    if (!object.is_object()) {
        return nullptr;
    }
    auto it = object.find(key);
    return it == object.end() ? nullptr : &*it;
}
}

/// @brief Abstract transport class.
///
/// The transport calls the registered message handle when a new message arives.
/// `send` sends a message over the transport.
template<class Json = nlohmann::json>
class BasicTransport
{
public:
    typedef std::function<void(const Json &)> message_handler;

    virtual void send(const Json &s) = 0;
    virtual void register_message_handler(message_handler handler) = 0;
};

/// @brief Thin helper class for implicitly converting json data types
template<class Json>
struct json_unwrap
{
    static const Json NullJson;

    const Json &_json;

    json_unwrap() : _json(NullJson) {}
    explicit json_unwrap(const Json &j) : _json(j) {}
    const Json &json() const { return _json; }

    /// The JSON value itself. Without it, the conversion to const Json&
    /// is ambiguous.
    operator const Json &() const { return _json; }

    template<class T>
    operator T() { return _json.template get<T>(); }
};

template<class Json>
const Json json_unwrap<Json>::NullJson {};

enum BasicQWebChannelMessageTypes {
    QSignal = 1,
    PropertyUpdate = 2,
    Init = 3,
    Idle = 4,
    Debug = 5,
    InvokeMethod = 6,
    ConnectToSignal = 7,
    DisconnectFromSignal = 8,
    SetProperty = 9,
    Response = 10,
};

template<class Json>
class BasicQObject;

template<class Json = nlohmann::json>
class BasicQWebChannel
{
public:
    using json_t = Json;
    using string_t = typename json_t::string_t;

    typedef std::function<void(BasicQWebChannel*)> InitCallbackHandler;
    typedef std::function<void(const json_t &)> CallbackHandler;

    /// @brief Initializes the webchannel with the given `transport`. Optionally, an `initCallback`
    ///        can be invoked when the webchannel has successfully been initialized.
    BasicQWebChannel(BasicTransport<json_t> &transport, InitCallbackHandler initCallback = InitCallbackHandler());

    /// @brief Destroys the webchannel and deletes all objects it created
    ~BasicQWebChannel();

    /// @brief Returns a map of all objects exported by the webchannel
    const std::map<string_t, BasicQObject<json_t>*> &objects() const { return _objects; }

    /// @brief Returns the object with @p name or nullptr if it doesn't exist
    BasicQObject<json_t> *object(const string_t &name) const;

    /// @brief Returns whether property caching is enabled
    bool property_caching() const { return propertyCachingEnabled; }

    /// @brief Enables or disables property caching
    void set_property_caching(bool enabled) { propertyCachingEnabled = enabled; }

    /// @brief Returns whether auto-idling after processing property updates is enabled
    bool auto_idle() const { return _autoIdle; }
    /// @brief Enable or disable auto-idling after processing property updates
    void set_auto_idle(bool enabled);
    /// @brief Explicitly notify the host that the client is idle
    void idle();

    /// @brief Sends a debug message to the host
    void debug(const json_t &message)
    {
        this->exec(json_t { { "type", BasicQWebChannelMessageTypes::Debug },
                            { "data", message } });
    }

    /// @brief Tells the channel that the transport closed the connection.
    ///
    /// The channel then drops the callbacks of pending calls, ignores
    /// further messages and sends nothing: calls, property writes and
    /// signal connections fail. A channel does not reconnect; make a new
    /// one for a new connection.
    void connection_closed();

    /// @brief Returns whether the connection closed
    bool closed() const { return _closed; }

private:
    void connection_made(const json_t &data);
    void message_handler(const json_t &msg);

    void send(const json_t &o);
    bool exec(json_t data, CallbackHandler callback = CallbackHandler());

    void handle_signal(const json_t &message);
    void handle_response(const json_t &message);
    void handle_property_update(const json_t &message);
    void update_properties(const json_t &updates);

    friend class BasicQObject<json_t>;

    BasicTransport<json_t> &transport;

    std::map<string_t, BasicQObject<json_t>*> _objects;

    InitCallbackHandler initCallback;
    std::map<unsigned int, CallbackHandler> execCallbacks;
    unsigned int execId = 0;
    bool _initialized = false;
    bool _closed = false;
    bool propertyCachingEnabled = true;
    bool _autoIdle = true;
};

using Transport = BasicTransport<>;
using QWebChannel = BasicQWebChannel<>;

}

#endif // QWEBCHANNEL_FWD_H
