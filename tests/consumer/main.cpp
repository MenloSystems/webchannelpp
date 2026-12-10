/*
 * This file is part of WebChannel++.
 * Copyright (C) 2026, Menlo Systems GmbH
 * License: Dual-licensed under LGPLv3 and GPLv2+
 */

#include <webchannelpp/qwebchannelpp.h>

#include <vector>

namespace {

class Transport : public WebChannelPP::Transport
{
public:
    std::vector<nlohmann::json> messages;

    void send(const nlohmann::json &message) override
    {
        messages.push_back(message);
    }

    void register_message_handler(message_handler) override {}
};

} // namespace

int main()
{
    Transport transport;
    WebChannelPP::QWebChannel channel(transport);
    return transport.messages.size() == 1 ? 0 : 1;
}
