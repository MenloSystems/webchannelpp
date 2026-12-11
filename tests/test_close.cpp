/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

using namespace Fixture;

/**
 * @scenario The connection closes
 * @given An initialized channel
 * @when  The transport reports that the connection closed
 * @then  The channel is closed
 */
TEST_CASE("connection_closed closes the channel")
{
    // GIVEN: An open channel.
    Channel c;
    CHECK_FALSE(c.channel->closed());

    // WHEN: The connection closes.
    c.channel->connection_closed();

    // THEN: The channel is closed.
    CHECK(c.channel->closed());
}

/**
 * @scenario The connection closes while a method call is pending
 * @given A channel with a pending method call
 * @when  The connection closes, and a response arrives anyway
 * @then  The callback of the call does not run
 */
TEST_CASE("closing the connection drops pending callbacks")
{
    // GIVEN: A method call waits for its response.
    Channel c;
    int calls = 0;
    c.object("chatserver")->invoke("login", {},
                                   [&](const json &) { ++calls; });

    // WHEN: The connection closes, and the response arrives.
    c.channel->connection_closed();
    c.answerLastCall(true);

    // THEN: The callback did not run.
    CHECK(calls == 0);
}

/**
 * @scenario A method is called after the connection closed
 * @given A channel whose connection closed
 * @when  A remote method is called
 * @then  The call fails, and nothing is sent
 */
TEST_CASE("a call after close fails and sends nothing")
{
    // GIVEN: The connection closed.
    Channel c;
    c.channel->connection_closed();
    c.transport.messages.clear();

    // WHEN: A method is called.
    const bool sent = c.object("chatserver")->invoke("sendMessage", { "hi" });

    // THEN: Nothing went out.
    CHECK_FALSE(sent);
    CHECK(c.transport.messages.empty());
}

/**
 * @scenario A property is written after the connection closed
 * @given A channel whose connection closed
 * @when  A property is written
 * @then  The write fails, nothing is sent, and the cache keeps the old value
 */
TEST_CASE("a property write after close fails and keeps the value")
{
    // GIVEN: The connection closed.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    c.channel->connection_closed();
    c.transport.messages.clear();

    // WHEN: The user list is written.
    const bool sent = chatserver->set_property("userList", json { "bob" });

    // THEN: Nothing went out, and the old list stays.
    CHECK_FALSE(sent);
    CHECK(c.transport.messages.empty());
    CHECK(chatserver->property("userList").json() == json { "alice" });
}

/**
 * @scenario A signal is connected after the connection closed
 * @given A channel whose connection closed
 * @when  A callback connects to a signal
 * @then  The connect fails, and nothing is sent
 */
TEST_CASE("a signal connect after close fails and sends nothing")
{
    // GIVEN: The connection closed.
    Channel c;
    c.channel->connection_closed();
    c.transport.messages.clear();

    // WHEN: A callback connects.
    const unsigned int id = c.object("chatserver")->connect("newMessage",
                                                            []() {});

    // THEN: There is no connection, and nothing went out.
    CHECK(id == 0);
    CHECK(c.transport.messages.empty());
}

/**
 * @scenario Messages after the connection closed
 * @given A callback on a signal, and a channel whose connection closed
 * @when  The signal arrives anyway
 * @then  The callback does not run
 */
TEST_CASE("messages after close are ignored")
{
    // GIVEN: A callback on newMessage, and the connection closed.
    Channel c;
    int calls = 0;
    c.object("chatserver")->connect("newMessage", [&]() { ++calls; });
    c.channel->connection_closed();

    // WHEN: The signal arrives.
    c.transport.receive(signal("chatserver", NewMessageIndex));

    // THEN: The callback did not run.
    CHECK(calls == 0);
}

/**
 * @scenario The init callback closes the connection
 * @given An init callback that reports a closed connection
 * @when  The init response arrives
 * @then  The channel sends no idle message
 */
TEST_CASE("no idle is sent when the init callback closes the connection")
{
    // GIVEN: The init callback closes the connection.
    PendingChannel pending([](QWebChannel *ch) { ch->connection_closed(); });

    // WHEN: The init response arrives.
    pending.initialize(json::object());

    // THEN: No idle went out.
    CHECK(pending.transport.count(MsgType::Idle) == 0);
}
