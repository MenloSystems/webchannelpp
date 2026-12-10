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
 * @scenario Invalid init data
 * @given A channel with an init callback that waits for its init response
 * @when  The init response holds no object
 * @then  The init callback runs without objects, and the channel reports
 *        idle
 */
TEST_CASE("invalid init data still completes the initialization")
{
    // GIVEN: A channel that counts the calls of its init callback.
    int initCalls = 0;
    PendingChannel pending([&](QWebChannel *) { ++initCalls; });

    // WHEN: The init response holds an array.
    pending.initialize(json::array());

    // THEN: The initialization completed without objects.
    CHECK(initCalls == 1);
    CHECK(pending.channel->objects().empty());
    CHECK(pending.transport.count(MsgType::Idle) == 1);
}

/**
 * @scenario Malformed object data at init
 * @given A channel that waits for its init response
 * @when  The init response holds an object with malformed data next to a
 *        valid one
 * @then  The channel skips the malformed object and keeps the valid one
 */
TEST_CASE("an object with malformed data at init is skipped")
{
    // GIVEN: A channel without objects.
    PendingChannel pending;

    // WHEN: The init response holds a malformed and a valid object.
    CHECK_NOTHROW(pending.initialize({ { "broken", malformedObject() },
                                       { "chatserver", chatserver() } }));

    // THEN: Only the valid object exists.
    CHECK(pending.channel->object("broken") == nullptr);
    CHECK(pending.channel->object("chatserver") != nullptr);
}

/**
 * @scenario Malformed object data in a response
 * @given An initialized channel with a pending method call
 * @when  The call returns a new object with malformed data
 * @then  The callback receives null, and the channel does not know the
 *        object
 */
TEST_CASE("an object with malformed data in a response is dropped")
{
    // GIVEN: A pending call of login().
    Channel c;
    json result = "no result";
    c.object("chatserver")->invoke("login", {},
                                   [&](const json &r) { result = r; });
    json broken = wrappedObject("broken");
    broken["data"] = malformedObject();

    // WHEN: The call returns the malformed object.
    CHECK_NOTHROW(c.answerLastCall(broken));

    // THEN: The callback got null, and the object does not exist.
    CHECK(result.is_null());
    CHECK(c.object("broken") == nullptr);
}

/**
 * @scenario An object without a valid id in a response
 * @given An initialized channel with a pending method call
 * @when  The call returns an object whose id is no string
 * @then  The callback receives null
 */
TEST_CASE("an object with an invalid id in a response is dropped")
{
    // GIVEN: A pending call of login().
    Channel c;
    json result = "no result";
    c.object("chatserver")->invoke("login", {},
                                   [&](const json &r) { result = r; });
    json invalid = wrappedObject("invalid");
    invalid["id"] = json::array();

    // WHEN: The call returns the object with an invalid id.
    CHECK_NOTHROW(c.answerLastCall(invalid));

    // THEN: The callback got null.
    CHECK(result.is_null());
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
