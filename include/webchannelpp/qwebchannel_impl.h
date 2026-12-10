/*
 * This file is part of WebChannel++.
 * Copyright (C) 2016 - 2018, Menlo Systems GmbH
 * Copyright (C) 2016 The Qt Company Ltd.
 * Copyright (C) 2016 Klarälvdalens Datakonsult AB, a KDAB Group company
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#ifndef QWEBCHANNEL_IMPL_H
#define QWEBCHANNEL_IMPL_H

#include <exception>

#include "qwebchannel_fwd.h"
#include "qobject_fwd.h"

namespace WebChannelPP
{

template<class Json>
inline BasicQWebChannel<Json>::BasicQWebChannel(BasicTransport<json_t> &transport, InitCallbackHandler initCallback)
    : transport(transport), initCallback(initCallback)
{
    transport.register_message_handler(std::bind(&BasicQWebChannel::message_handler, this, std::placeholders::_1));

    this->exec(json_t { { "type", BasicQWebChannelMessageTypes::Init } },
               std::bind(&BasicQWebChannel::connection_made, this, std::placeholders::_1));
}

template<class Json>
inline BasicQWebChannel<Json>::~BasicQWebChannel()
{
    // connection_made()/unwrapQObject() allocate the BasicQObjects in _objects
    // with `new` and nothing freed them, so each reconnect leaked the entire
    // remote object graph. The channel owns these objects, so delete them on
    // destruction. Objects torn down earlier via the remote "destroyed" signal
    // remove themselves from _objects first, so this neither double-frees nor
    // misses any. Take a copy of the pointers because ~BasicQObject mutates the
    // created_objects() registry (but not _objects).
    const auto objects = _objects;
    _objects.clear();
    for (const auto &kv : objects) {
        delete kv.second;
    }
}

template<class Json>
inline void BasicQWebChannel<Json>::set_auto_idle(bool enabled)
{
    if (_autoIdle == enabled) {
        return;
    }

    _autoIdle = enabled;
    if (_autoIdle) {
        idle();
    }
}

template<class Json>
inline void BasicQWebChannel<Json>::idle()
{
    this->exec(json_t { { "type", BasicQWebChannelMessageTypes::Idle } } );
}

template<class Json>
inline void BasicQWebChannel<Json>::connection_closed()
{
    _closed = true;
    execCallbacks.clear();
}

template<class Json>
inline void BasicQWebChannel<Json>::connection_made(const json_t &data)
{
    _initialized = true;
    if (!data.is_object()) {
        // Initialize without objects, so that the client does not wait
        // forever
        std::cerr << "Invalid init data received: " << data << std::endl;
    } else {
        for (auto prop = data.begin(); prop != data.end(); ++prop) {
            try {
                new BasicQObject<json_t>(prop.key(), prop.value(), this);
            } catch (const std::exception &e) {
                std::cerr << "Invalid data of object " << prop.key()
                          << " received: " << e.what() << std::endl;
            }
        }
    }

    // now unwrap properties, which might reference other registered objects
    for (const auto &kv : _objects) {
        kv.second->unwrapProperties();
    }
    if (initCallback) {
        initCallback(this);
    }

    if (_autoIdle && !_closed) {
        idle();
    }
}


template<class Json>
inline BasicQObject<Json> *BasicQWebChannel<Json>::object(const string_t &name) const
{
    auto it = _objects.find(name);
    if (it == _objects.end()) {
        return nullptr;
    }
    return it->second;
}


template<class Json>
inline void BasicQWebChannel<Json>::send(const json_t &o)
{
    transport.send(o);
}


template<class Json>
inline void BasicQWebChannel<Json>::message_handler(const json_t &data)
{
    if (_closed) {
        return;
    }

    const json_t *type = detail::member(data, "type");
    if (!type || !type->is_number_integer()) {
        std::cerr << "invalid message received: " << data << std::endl;
        return;
    }

    const int messageType = type->template get<int>();
    if (messageType == BasicQWebChannelMessageTypes::Response) {
        this->handle_response(data);
        return;
    }

    if (!_initialized) {
        // The objects do not exist yet, so nothing can refer to them
        return;
    }

    switch (messageType)
    {
    case BasicQWebChannelMessageTypes::QSignal:
        this->handle_signal(data);
        break;
    case BasicQWebChannelMessageTypes::PropertyUpdate:
        this->handle_property_update(data);
        break;
    default:
        std::cerr << "invalid message received: " << data << std::endl;
        break;
    }
}


template<class Json>
inline bool BasicQWebChannel<Json>::exec(json_t data, CallbackHandler callback)
{
    if (_closed) {
        return false;
    }

    if (!callback) {
        // if no callback is given, send directly
        this->send(data);
        return true;
    }

    if (data.count("id")) {
        std::cerr << "Cannot exec message with property \"id\": " << data << std::endl;
        return false;
    }

    const unsigned int id = this->execId++;
    data["id"] = id;
    this->execCallbacks[id] = callback;
    try {
        this->send(data);
    } catch (...) {
        // No response will come
        this->execCallbacks.erase(id);
        throw;
    }
    return true;
}


template<class Json>
inline void BasicQWebChannel<Json>::handle_signal(const json_t &message)
{
    const json_t *object = detail::member(message, "object");
    const json_t *signal = detail::member(message, "signal");
    if (!object || !object->is_string()
        || !signal || !signal->is_number_integer()) {
        std::cerr << "Invalid signal message received: " << message
                  << std::endl;
        return;
    }

    const json_t *args = detail::member(message, "args");
    auto it = this->_objects.find(object->template get<string_t>());
    if (it != this->_objects.end()) {
        it->second->signalEmitted(
            signal->template get<int>(),
            args && args->is_array() ? *args : json_t::array());
    } else {
        std::cerr << "Unhandled signal: " << *object << "::" << *signal
                  << std::endl;
    }
}


template<class Json>
inline void BasicQWebChannel<Json>::handle_response(const json_t &message)
{
    const json_t *id = detail::member(message, "id");
    // Parsed JSON has unsigned ids, JSON built in code may have signed ones
    if (!id || !id->is_number_integer()) {
        std::cerr << "Invalid response message received: " << message
                  << std::endl;
        return;
    }

    auto it = this->execCallbacks.find(id->template get<unsigned int>());
    if (it == this->execCallbacks.end()) {
        std::cerr << "Response to an unknown call received: " << message
                  << std::endl;
        return;
    }

    // Forget the call first: the callback may throw
    const CallbackHandler callback = std::move(it->second);
    this->execCallbacks.erase(it);

    const json_t *data = detail::member(message, "data");
    callback(data ? *data : json_t());
}


template<class Json>
inline void BasicQWebChannel<Json>::handle_property_update(const json_t &message)
{
    const json_t *updates = detail::member(message, "data");
    if (!updates || !updates->is_array()) {
        std::cerr << "Invalid property update received: " << message
                  << std::endl;
        return;
    }

    try {
        update_properties(*updates);
    } catch (...) {
        // The server waits for idle before it sends further updates
        if (_autoIdle) {
            idle();
        }
        throw;
    }

    if (_autoIdle) {
        idle();
    }
}


template<class Json>
inline void BasicQWebChannel<Json>::update_properties(const json_t &updates)
{
    for (const json_t &data : updates) {
        const json_t *object = detail::member(data, "object");
        const json_t *sigs = detail::member(data, "signals");
        const json_t *properties = detail::member(data, "properties");
        if (!object || !object->is_string()) {
            std::cerr << "Invalid property update received: " << data
                      << std::endl;
            continue;
        }

        auto it = this->_objects.find(object->template get<string_t>());
        if (it != this->_objects.end()) {
            const json_t none = json_t::object();
            it->second->propertyUpdate(
                sigs && sigs->is_object() ? *sigs : none,
                properties && properties->is_object() ? *properties : none);
        } else {
            std::cerr << "Unhandled property updates: " << *object << "::"
                      << (properties ? *properties : json_t()) << std::endl;
        }
    }
}

}

#endif // QWEBCHANNEL_IMPL_H
