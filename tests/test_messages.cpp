/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

#include <vector>

using namespace Fixture;

/**
 * @scenario The server sends an update before the objects
 * @given A channel that waits for its init response
 * @when  A property update arrives
 * @then  The channel ignores it and does not report idle
 */
TEST_CASE("messages before initialization are ignored")
{
    // GIVEN: A channel without objects.
    PendingChannel pending;

    // WHEN: A property update arrives.
    pending.transport.receive(propertyUpdate(
        "chatserver", json::object(),
        { { std::to_string(UserListIndex), { "bob" } } }));

    // THEN: The channel did not answer with idle.
    CHECK(pending.transport.count(MsgType::Idle) == 0);
}

/**
 * @scenario A response to no request
 * @given An initialized channel
 * @when  A response with an unknown id arrives
 * @then  The channel ignores it
 */
TEST_CASE("an unknown response id is ignored")
{
    // GIVEN: A channel without pending calls.
    Channel c;
    const int unknownId = 4711;

    // WHEN, THEN: A response to an unknown call arrives without harm.
    CHECK_NOTHROW(c.transport.receive(response(unknownId, nullptr)));
}

/**
 * @scenario Malformed messages
 * @given An initialized channel
 * @when  Messages without the fields of their type arrive
 * @then  The channel ignores them
 */
TEST_CASE("malformed messages are ignored")
{
    // GIVEN: An initialized channel.
    Channel c;

    // WHEN, THEN: Messages without type, object or data do no harm.
    CHECK_NOTHROW(c.transport.receive(json::object()));
    CHECK_NOTHROW(c.transport.receive({ { "type", "signal" } }));
    CHECK_NOTHROW(c.transport.receive({ { "type", MsgType::QSignal } }));
    CHECK_NOTHROW(c.transport.receive({ { "type", MsgType::PropertyUpdate } }));
    CHECK_NOTHROW(c.transport.receive(json::array()));
}

/**
 * @scenario A debug message to the server
 * @given An initialized channel
 * @when  The client sends a debug message
 * @then  The server receives it
 */
TEST_CASE("debug sends a debug message")
{
    // GIVEN: An initialized channel.
    Channel c;

    // WHEN: The client sends a debug message.
    c.channel->debug("hello");

    // THEN: It went out.
    CHECK(c.transport.last(MsgType::Debug)["data"] == "hello");
}

/**
 * @scenario A response id with a signed integer type
 * @given A pending method call
 * @when  Its response arrives with the id as a signed integer, as a JSON
 *        value built in code has it
 * @then  The callback gets the result
 */
TEST_CASE("a response id may be a signed integer")
{
    // GIVEN: login() waits for its response.
    Channel c;
    std::vector<json> results;
    c.object("chatserver")->invoke(
        "login", {}, [&](const json &result) { results.push_back(result); });
    const json unsignedId = c.transport.last(MsgType::InvokeMethod)["id"];

    // WHEN: The response carries the id as a signed integer.
    c.transport.receive(response(unsignedId.get<int>(), true));

    // THEN: The callback got the result.
    CHECK(results == std::vector<json> { true });
}
