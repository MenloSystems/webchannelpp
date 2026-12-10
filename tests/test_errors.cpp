/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

#include <stdexcept>

using namespace Fixture;

/**
 * @scenario A notify callback throws
 * @given A callback on a property notify signal that throws
 * @when  A property update arrives
 * @then  The exception reaches the transport, and the server still learns
 *        that the client is idle
 */
TEST_CASE("idle is sent when a notify callback throws")
{
    // GIVEN: The userListChanged callback throws.
    Channel c;
    c.object("chatserver")->connect("userListChanged", []() {
        throw std::runtime_error("callback failed");
    });
    c.transport.messages.clear();

    // WHEN: The user list changes.
    CHECK_THROWS_AS(c.transport.receive(propertyUpdate(
                        "chatserver",
                        { { std::to_string(UserListChangedIndex),
                            json::array() } },
                        { { std::to_string(UserListIndex), { "bob" } } })),
                    std::runtime_error);

    // THEN: Idle went out anyway.
    CHECK(c.transport.count(MsgType::Idle) == 1);
}

/**
 * @scenario Sending a call fails
 * @given A transport whose send throws
 * @when  A method is called with a callback, and a response with the id of
 *        the call arrives later
 * @then  The exception reaches the caller, and the callback never runs
 */
TEST_CASE("a failed send keeps no callback")
{
    // GIVEN: The transport fails.
    Channel c;
    c.transport.failing = true;
    int calls = 0;

    // WHEN: A call fails, and a response with its id arrives.
    CHECK_THROWS_AS(c.object("chatserver")->invoke(
                        "login", {}, [&](const json &) { ++calls; }),
                    std::runtime_error);
    c.answerLastCall(true);

    // THEN: The callback did not run.
    CHECK(calls == 0);
}

/**
 * @scenario Connecting to a signal fails
 * @given A transport whose send throws
 * @when  A callback connects to a signal, the transport recovers, another
 *        callback connects to the same signal, and the signal arrives
 * @then  The first connect throws, the second one asks the server for the
 *        signal, and only the second callback runs
 */
TEST_CASE("a failed connect keeps no connection")
{
    // GIVEN: The transport fails.
    Channel c;
    c.transport.failing = true;
    int failedCalls = 0;
    int calls = 0;

    // WHEN: A connect fails, a second one succeeds, and the signal arrives.
    CHECK_THROWS_AS(c.object("chatserver")->connect(
                        "newMessage", [&]() { ++failedCalls; }),
                    std::runtime_error);
    c.transport.failing = false;
    c.transport.messages.clear();
    c.object("chatserver")->connect("newMessage", [&]() { ++calls; });
    c.transport.receive(signal("chatserver", NewMessageIndex));

    // THEN: The server was asked for the signal, and only the second
    // callback ran.
    CHECK(c.transport.count(MsgType::ConnectToSignal) == 1);
    CHECK(failedCalls == 0);
    CHECK(calls == 1);
}

/**
 * @scenario A response callback throws
 * @given A method call whose callback throws
 * @when  The response arrives twice
 * @then  The exception reaches the transport, and the callback runs once
 */
TEST_CASE("a throwing response callback runs once")
{
    // GIVEN: The callback of login() throws.
    Channel c;
    int calls = 0;
    c.object("chatserver")->invoke("login", {}, [&](const json &) {
        ++calls;
        throw std::runtime_error("callback failed");
    });

    // WHEN: The response arrives twice.
    CHECK_THROWS_AS(c.answerLastCall(true), std::runtime_error);
    CHECK_NOTHROW(c.answerLastCall(true));

    // THEN: The callback ran once.
    CHECK(calls == 1);
}
