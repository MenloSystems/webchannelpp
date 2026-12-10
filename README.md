# WebChannel++

WebChannel++ is a client of [Qt WebChannel](https://doc.qt.io/qt-6/qtwebchannel-index.html)
in C++14. It connects to the objects that a Qt application publishes
through a `QWebChannel`. It reads their properties, calls their methods, and
receives their signals.

WebChannel++ is header-only. It needs only the standard library and
[Niels Lohmann's JSON library](https://github.com/nlohmann/json). A copy of
nlohmann/json 3.12.0 is included.

## Getting WebChannel++

With CMake, add the repository as a subdirectory, or fetch it:

```cmake
include(FetchContent)
FetchContent_Declare(webchannelpp
    GIT_REPOSITORY https://github.com/MenloSystems/webchannelpp.git
    GIT_TAG master)
FetchContent_MakeAvailable(webchannelpp)

target_link_libraries(myapp PRIVATE webchannelpp::webchannelpp)
```

You can also install it with `cmake --install` and use
`find_package(webchannelpp)`. Without CMake, add `include/` to the include
path. To use an installed nlohmann/json instead of the copy, define
`WEBCHANNELPP_USE_GLOBAL_JSON`: the headers then include
`<nlohmann/json.hpp>`.

| CMake option                  | Default             | Effect                                               |
|-------------------------------|---------------------|------------------------------------------------------|
| `WEBCHANNELPP_USE_SYSTEM_JSON` | `OFF`               | Use an installed nlohmann/json 3.11 or newer instead of the copy |
| `WEBCHANNELPP_BUILD_TESTS`    | `ON` at top level   | Build the tests                                      |
| `WEBCHANNELPP_ASIO_TESTS`     | `ON`                | Build the test of the asio transport                 |
| `WEBCHANNELPP_INSTALL`        | `ON` at top level   | Make `cmake --install` install WebChannel++          |

## Usage

WebChannel++ does not do networking itself. Give it a transport: a
subclass of `WebChannelPP::Transport` that sends messages and hands
received messages to the channel.

```c++
#include <webchannelpp/qwebchannelpp.h>

class MyTransport : public WebChannelPP::Transport
{
public:
    void send(const nlohmann::json &message) override
    {
        // Send message.dump() to the server
    }

    void register_message_handler(message_handler handler) override
    {
        // Call handler with each message that arrives
        m_handler = std::move(handler);
    }

    // Call when the connection closes
    std::function<void()> onClosed;

private:
    message_handler m_handler;
};
```

The channel requests the objects as soon as it exists and calls its init
callback when they have arrived:

```c++
MyTransport transport;
WebChannelPP::QWebChannel channel(transport, [](WebChannelPP::QWebChannel *ch) {
    WebChannelPP::QObject *chatserver = ch->object("chatserver");

    // Properties come from a cache that property updates keep current
    std::vector<std::string> users = chatserver->property("userList");

    // Method calls are asynchronous: the last callable argument receives
    // the result
    chatserver->invoke("login", "bob", [](bool ok) {
        std::cout << "Logged in: " << ok << std::endl;
    });

    // Signal callbacks take the signal arguments
    chatserver->connect("newMessage",
                        [](std::string time, std::string text) {
        std::cout << time << ": " << text << std::endl;
    });
});
transport.onClosed = [&]() { channel.connection_closed(); };
```

`property()` and the arguments of callbacks convert to any type that
nlohmann/json can convert to. Call `.json()` on a property for the JSON
value itself.

### Closing

Tell the channel when the connection closes with `connection_closed()`.
The channel then drops the callbacks of pending calls and ignores further
messages. `invoke()` and `set_property()` return `false`, and `connect()`
returns 0. A channel does not reconnect: make a new channel for a new
connection.

### Threads

A channel is not thread-safe. Call it and its objects from one thread, and
have the transport call the message handler in that thread.

### Objects in properties and arguments

nlohmann/json cannot convert plain pointers. To pass a `QObject` to a
method, or to read one from a property or a result, use `QObject::Ptr`.
It converts to and from `QObject*`:

```c++
// WebChannelPP::QObject *value = obj->property("value");  // does not compile
WebChannelPP::QObject::Ptr value = obj->property("value");
```

The channel owns all objects. They live until the server reports that they
were destroyed or the channel goes away.

### The asio transport

`webchannelpp/asio_transport.h` holds `AsioTransport`, a transport over a
TCP socket of the standalone [asio](https://think-async.com) library. Each
message is one line of JSON. `set_close_handler()` reports a closed
connection. `tests/test_asio_transport.cpp` shows how to use it.

### Other JSON types

`BasicQWebChannel<Json>`, `BasicQObject<Json>` and `BasicTransport<Json>`
take any `nlohmann::basic_json` type, for example one with a string type
of your own. `QWebChannel`, `QObject` and `Transport` use `nlohmann::json`.

## Tests

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The tests use [doctest](https://github.com/doctest/doctest). CMake uses an
installed doctest, or downloads it. The test of the asio transport also
uses an installed asio, or downloads it.

## License

WebChannel++ derives from the JavaScript client of Qt WebChannel. Like
Qt WebChannel, it is licensed under the LGPL version 3, or the GPL
version 2 or later: see `LICENSE.LGPL3` and `LICENSE.GPL2`.
