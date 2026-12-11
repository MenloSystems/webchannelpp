/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include "fixture.h"

#include <doctest/doctest.h>

#include <map>
#include <string>
#include <vector>

namespace {

/// A string type that compares with integers, like a QByteArray wrapper.
/// nlohmann/json then takes an integer index for an object key.
struct CompatString : std::string
{
    using std::string::string;
    CompatString() = default;
    CompatString(const std::string &other) : std::string(other) {}
};

inline bool operator<(const CompatString &, int) { return false; }
inline bool operator<(int, const CompatString &) { return false; }

using CompatJson = nlohmann::basic_json<std::map, std::vector, CompatString>;
using CompatChannel = WebChannelPP::BasicQWebChannel<CompatJson>;

class CompatTransport : public WebChannelPP::BasicTransport<CompatJson>
{
public:
    std::vector<CompatJson> messages;
    message_handler handler;

    void send(const CompatJson &message) override
    {
        messages.push_back(message);
    }

    void register_message_handler(message_handler h) override
    {
        handler = std::move(h);
    }
};

} // namespace

/**
 * @scenario A JSON type with a string type of its own
 * @given A channel on a JSON type whose strings compare with integers
 * @when  The init response arrives
 * @then  The channel reads the arrays of the init data by index
 */
TEST_CASE("a JSON type with a custom string type initializes")
{
    // GIVEN: A channel on CompatJson.
    CompatTransport transport;
    CompatChannel channel(transport);

    // WHEN: The chat server object arrives.
    transport.handler(CompatJson {
        { "type", Fixture::MsgType::Response },
        { "id", transport.messages.at(0)["id"] },
        { "data", { { "chatserver",
                      CompatJson::parse(Fixture::chatserver().dump()) } } } });

    // THEN: The property and its notify signal exist.
    const auto *chatserver = channel.object("chatserver");
    REQUIRE(chatserver != nullptr);
    CHECK(chatserver->notifySignalForProperty("userList")
          == "userListChanged");
}
