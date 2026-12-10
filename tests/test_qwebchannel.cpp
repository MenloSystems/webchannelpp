/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

#include <functional>
#include <set>
#include <string>

using namespace Fixture;

/**
 * @scenario The server answers the init request
 * @given A channel that sent its init request
 * @when  The init response with one object arrives
 * @then  The channel registers the object and tells the server it is idle
 */
TEST_CASE("init registers the objects and sends idle")
{
    // GIVEN: A channel that waits for its objects.
    PendingChannel pending;
    CHECK(pending.transport.messages.at(0)["type"] == MsgType::Init);

    // WHEN: The init response arrives.
    pending.initialize({ { "chatserver", chatserver() } });

    // THEN: The object exists, and the last message is idle.
    CHECK(pending.channel->objects().size() == 1);
    CHECK(pending.channel->object("chatserver") != nullptr);
    CHECK(pending.transport.messages.back()["type"] == MsgType::Idle);
}

/**
 * @scenario The init callback
 * @given A channel with an init callback
 * @when  The init response arrives
 * @then  The callback runs with the channel
 */
TEST_CASE("init callback is invoked with the channel")
{
    // GIVEN: A channel that records its init callback.
    std::vector<QWebChannel *> seen;
    PendingChannel pending([&](QWebChannel *ch) { seen.push_back(ch); });

    // WHEN: The init response arrives.
    pending.initialize(json::object());

    // THEN: The callback saw the channel.
    CHECK(seen == std::vector<QWebChannel *> { pending.channel.get() });
}

/**
 * @scenario The interface of a remote object
 * @given An initialized channel
 * @when  The methods, properties, signals and enums of an object are listed
 * @then  They match the init data
 */
TEST_CASE("the remote interface is listed")
{
    // GIVEN: The chat server object.
    Channel c;
    QObject *chatserver = c.object("chatserver");

    // WHEN: Its interface is listed.
    const auto methods = chatserver->methods();
    const auto properties = chatserver->properties();
    const auto signalNames = chatserver->signalNames();

    // THEN: It holds the members of the init data.
    CHECK(methods.count("login") == 1);
    CHECK(methods.count("sendMessage") == 1);
    CHECK(properties == std::set<std::string> { "userList" });
    CHECK(signalNames.count("newMessage") == 1);
    CHECK(signalNames.count("userListChanged") == 1);
    CHECK(chatserver->enums().at("Color").at("Red") == 1);
}

/**
 * @scenario Reading a property
 * @given An initialized channel
 * @when  A property is read
 * @then  It has the value of the init data
 */
TEST_CASE("a property starts from the init value")
{
    // GIVEN: The chat server object.
    Channel c;

    // WHEN: The user list is read.
    const json userList = c.object("chatserver")->property("userList").json();

    // THEN: It is the list of the init data.
    CHECK(userList == json { "alice" });
}

/**
 * @scenario Writing a property
 * @given An initialized channel
 * @when  A property is written
 * @then  The server receives the value, and the cache holds it
 */
TEST_CASE("the property setter sends the new value")
{
    // GIVEN: The chat server object.
    Channel c;
    QObject *chatserver = c.object("chatserver");

    // WHEN: The user list is written.
    chatserver->set_property("userList", json { "bob" });

    // THEN: The server receives it, and reading gives it back.
    const json msg = c.transport.last(MsgType::SetProperty);
    CHECK(msg["object"] == "chatserver");
    CHECK(msg["property"] == UserListIndex);
    CHECK(msg["value"] == json { "bob" });
    CHECK(chatserver->property("userList").json() == json { "bob" });
}

/**
 * @scenario A property update with its notify signal
 * @given A callback on the notify signal of a property
 * @when  A property update arrives
 * @then  The callback sees the new value in the cache
 */
TEST_CASE("a property update runs the notify callback after the cache update")
{
    // GIVEN: A callback reads the user list when it changes.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    std::vector<json> seen;
    chatserver->connect("userListChanged", [&]() {
        seen.push_back(chatserver->property("userList").json());
    });

    // WHEN: The user list changes on the server.
    c.transport.receive(propertyUpdate(
        "chatserver", { { std::to_string(UserListChangedIndex), json::array() } },
        { { std::to_string(UserListIndex), { "alice", "bob" } } }));

    // THEN: The callback saw the new list.
    CHECK(seen == std::vector<json> { json { "alice", "bob" } });
}

/**
 * @scenario Connecting to a signal
 * @given An initialized channel
 * @when  A callback connects to a signal and the server emits it
 * @then  The server is asked for the signal, and the callback gets the
 *        arguments
 */
TEST_CASE("connect to a signal and receive it")
{
    // GIVEN: The chat server object.
    Channel c;
    std::vector<std::vector<json>> seen;

    // WHEN: A callback connects, and the signal arrives.
    c.object("chatserver")->connect(
        "newMessage",
        std::function<void(const std::vector<json> &)>(
            [&](const std::vector<json> &args) { seen.push_back(args); }));
    c.transport.receive(signal("chatserver", NewMessageIndex,
                               { "12:00", "hi" }));

    // THEN: The server was asked for the signal, and the callback ran.
    CHECK(c.transport.last(MsgType::ConnectToSignal)["signal"]
          == NewMessageIndex);
    CHECK(seen == std::vector<std::vector<json>> { { "12:00", "hi" } });
}

/**
 * @scenario Disconnecting from a signal
 * @given A callback connected to a signal
 * @when  The callback disconnects and the server emits the signal
 * @then  The server is told, and the callback does not run
 */
TEST_CASE("disconnect from a signal")
{
    // GIVEN: A callback on newMessage.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    int calls = 0;
    const unsigned int id = chatserver->connect(
        "newMessage", [&]() { ++calls; });

    // WHEN: It disconnects, and the signal arrives.
    CHECK(chatserver->disconnect(id));
    c.transport.receive(signal("chatserver", NewMessageIndex));

    // THEN: The server was told, and the callback did not run.
    CHECK(c.transport.last(MsgType::DisconnectFromSignal)["signal"]
          == NewMessageIndex);
    CHECK(calls == 0);
}

/**
 * @scenario Calling a remote method
 * @given An initialized channel
 * @when  A method is called with a callback and the response arrives
 * @then  The server receives the call, and the callback gets the result
 */
TEST_CASE("a method call passes the response to the callback")
{
    // GIVEN: The chat server object.
    Channel c;
    std::vector<json> results;

    // WHEN: login() is called, and the server answers.
    CHECK(c.object("chatserver")->invoke(
        "login", { "bob" },
        [&](const json &result) { results.push_back(result); }));
    const json msg = c.transport.last(MsgType::InvokeMethod);
    c.answerLastCall(true);

    // THEN: The call carried the argument, and the callback got the result.
    CHECK(msg["method"] == LoginIndex);
    CHECK(msg["args"] == json { "bob" });
    CHECK(results == std::vector<json> { true });
}

/**
 * @scenario Passing an object to a remote method
 * @given Two objects on the channel
 * @when  One object is the argument of a method of the other
 * @then  The server receives the id of the object
 */
TEST_CASE("object arguments are marshalled by id")
{
    // GIVEN: Two objects.
    Channel c({ { "chatserver", chatserver() }, { "other", chatserver() } });

    // WHEN: One is passed to the other.
    c.object("chatserver")->invoke("sendMessage",
                                   QObject::Ptr(c.object("other")));

    // THEN: The server receives its id.
    CHECK(c.transport.last(MsgType::InvokeMethod)["args"]
          == json { { { "id", "other" } } });
}

/**
 * @scenario A method returns an object
 * @given An initialized channel
 * @when  The response of a call holds a new object
 * @then  The channel creates the object, and the callback gets it
 */
TEST_CASE("returned objects are unwrapped")
{
    // GIVEN: A call that waits for its response.
    Channel c;
    std::vector<QObject *> results;
    c.object("chatserver")->invoke("login", {}, [&](const json &result) {
        results.push_back(result.get<QObject::Ptr>());
    });

    // WHEN: The response holds the object room1.
    c.answerLastCall(wrappedObject("room1"));

    // THEN: room1 exists, and the callback got it.
    REQUIRE(results.size() == 1);
    CHECK(results[0] == c.object("room1"));
    CHECK(results[0]->property("userList").json() == json { "alice" });
}

/**
 * @scenario The server destroys an object
 * @given An object that a response created
 * @when  Its destroyed signal arrives
 * @then  The channel no longer has the object
 */
TEST_CASE("the destroyed signal unregisters the object")
{
    // GIVEN: room1 came with a response.
    Channel c;
    REQUIRE(c.receiveObject("room1") != nullptr);

    // WHEN: room1 is destroyed.
    c.transport.receive(signal("room1", DestroyedIndex));

    // THEN: The channel forgot it.
    CHECK(c.object("room1") == nullptr);
}

/**
 * @scenario An object property refers to another object
 * @given Init data with a property that refers to another object, at a
 *        property index that is not the first
 * @when  The channel initializes
 * @then  The property gives the other object
 */
TEST_CASE("init unwraps properties with non-contiguous indices")
{
    // GIVEN: client.peer refers to chatserver.
    const json client = json::parse(R"({
        "methods": [], "signals": [],
        "properties": [[9, "peer", null,
                        {"__QObject*__": true, "id": "chatserver"}]]
    })");

    // WHEN: The channel initializes.
    Channel c({ { "chatserver", chatserver() }, { "client", client } });

    // THEN: peer is the chat server.
    const QObject::Ptr peer = c.object("client")->property("peer");
    CHECK(peer.get() == c.object("chatserver"));
}

/**
 * @scenario A property holds an empty map
 * @given Init data with a property whose value is an empty map
 * @when  The channel initializes
 * @then  The property is an empty map, not null
 */
TEST_CASE("an empty map stays an empty map")
{
    // GIVEN: A property that holds {}.
    json data = chatserver();
    data["properties"][0][3] = json::object();

    // WHEN: The channel initializes.
    Channel c({ { "chatserver", data } });

    // THEN: The property is {}.
    CHECK(c.object("chatserver")->property("userList").json()
          == json::object());
}

/**
 * @scenario Callbacks that take JSON values
 * @given An initialized channel
 * @when  A method call and a signal connection use callbacks that take
 *        const json references, and the result and the signal arrive
 * @then  The callbacks get the JSON values
 */
TEST_CASE("callbacks may take const json references")
{
    // GIVEN: The chat server object.
    Channel c;
    QObject *chatserver = c.object("chatserver");
    std::vector<json> seen;

    // WHEN: Both callbacks take const json&, and the server answers.
    chatserver->invoke("login", "bob",
                       [&](const json &result) { seen.push_back(result); });
    chatserver->connect("newMessage",
                        [&](const json &time, const json &text) {
                            seen.push_back({ time, text });
                        });
    c.answerLastCall(true);
    c.transport.receive(signal("chatserver", NewMessageIndex,
                               { "12:00", "hi" }));

    // THEN: The callbacks got the values.
    CHECK(seen == std::vector<json> { true, { "12:00", "hi" } });
}
