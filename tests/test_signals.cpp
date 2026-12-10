/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace Fixture;

/**
 * @scenario Connecting a second callback to a signal
 * @given A signal with one connected callback
 * @when  A second callback connects to the same signal
 * @then  The server receives only one connectToSignal request, so that one
 *        disconnectFromSignal later releases the connection on the server
 */
TEST_CASE("a second connect sends no second connect request")
{
    // GIVEN: newMessage has one callback.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    chatserver->connect("newMessage", []() {});

    // WHEN: A second callback connects.
    chatserver->connect("newMessage", []() {});

    // THEN: The server was asked once.
    CHECK(c.transport.count(MsgType::ConnectToSignal) == 1);
}

/**
 * @scenario Disconnecting one of two callbacks
 * @given A signal with two connected callbacks
 * @when  One of them disconnects
 * @then  The server is not told, as the other callback still listens
 */
TEST_CASE("disconnecting one of two callbacks sends no disconnect request")
{
    // GIVEN: newMessage has two callbacks.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    const unsigned int first = chatserver->connect("newMessage", []() {});
    chatserver->connect("newMessage", []() {});

    // WHEN: The first one disconnects.
    chatserver->disconnect(first);

    // THEN: The server was not told.
    CHECK(c.transport.count(MsgType::DisconnectFromSignal) == 0);
}

/**
 * @scenario Disconnecting the last callback of the destroyed signal
 * @given A callback on the destroyed signal, which sent no connect request
 * @when  The callback disconnects
 * @then  The server receives no disconnectFromSignal request either
 */
TEST_CASE("disconnecting from destroyed sends no disconnect request")
{
    // GIVEN: A callback on destroyed.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    const unsigned int id = chatserver->connect("destroyed", []() {});

    // WHEN: It disconnects.
    chatserver->disconnect(id);

    // THEN: The server was neither asked nor told.
    CHECK(c.transport.count(MsgType::ConnectToSignal) == 0);
    CHECK(c.transport.count(MsgType::DisconnectFromSignal) == 0);
}

/**
 * @scenario A callback disconnects another one during an emission
 * @given Callbacks A and B connected to a signal
 * @when  The signal arrives and A disconnects B
 * @then  B is not called
 */
TEST_CASE("a callback disconnected during emission is not called")
{
    // GIVEN: A disconnects B when it is called.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    std::vector<std::string> seen;
    unsigned int idB = 0;
    chatserver->connect("newMessage", [&]() {
        seen.push_back("A");
        chatserver->disconnect(idB);
    });
    idB = chatserver->connect("newMessage", [&]() { seen.push_back("B"); });

    // WHEN: The signal arrives.
    c.transport.receive(signal("chatserver", NewMessageIndex));

    // THEN: Only A ran.
    CHECK(seen == std::vector<std::string> { "A" });
}

/**
 * @scenario A callback connects another one during an emission
 * @given Callback A connected to a signal
 * @when  The signal arrives and A connects callback B
 * @then  B runs from the next emission on
 */
TEST_CASE("a callback connected during emission runs from the next emission")
{
    // GIVEN: A connects another B whenever it is called.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    std::vector<std::string> seen;
    chatserver->connect("newMessage", [&]() {
        seen.push_back("A");
        chatserver->connect("newMessage", [&]() { seen.push_back("B"); });
    });

    // WHEN: The signal arrives twice.
    c.transport.receive(signal("chatserver", NewMessageIndex));
    c.transport.receive(signal("chatserver", NewMessageIndex));

    // THEN: The first B ran in the second emission, the second B not yet.
    CHECK(seen == std::vector<std::string> { "A", "A", "B" });
}

/**
 * @scenario The server reports the destruction of an object twice
 * @given An object that the destroyed signal already removed
 * @when  The destroyed signal arrives again for the same object
 * @then  The channel ignores it
 */
TEST_CASE("a repeated destroyed signal is ignored")
{
    // GIVEN: room1 arrived and was destroyed.
    Channel c;
    c.receiveObject("room1");
    c.transport.receive(signal("room1", DestroyedIndex));

    // WHEN, THEN: A second destroyed signal does no harm.
    CHECK_NOTHROW(c.transport.receive(signal("room1", DestroyedIndex)));
    CHECK(c.object("room1") == nullptr);
}

/**
 * @scenario Callbacks on the destroyed signal
 * @given A callback on the destroyed signal of an object
 * @when  The object is destroyed
 * @then  The callback runs while the object still exists
 */
TEST_CASE("destroyed callbacks run before the object goes away")
{
    // GIVEN: A callback reads the id of room1 when it is destroyed.
    Channel c;
    QObject *room1 = c.receiveObject("room1");
    std::vector<std::string> seen;
    room1->connect("destroyed", [&]() { seen.push_back(room1->id()); });

    // WHEN: room1 is destroyed.
    c.transport.receive(signal("room1", DestroyedIndex));

    // THEN: The callback saw the object.
    CHECK(seen == std::vector<std::string> { "room1" });
}
