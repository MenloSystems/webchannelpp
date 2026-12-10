# doctest: a single header, taken from an install or downloaded once
find_package(doctest 2.4 CONFIG QUIET)
if (NOT doctest_FOUND)
    include(FetchContent)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
        URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
        )
    FetchContent_MakeAvailable(doctest)
endif()

add_executable(tst_webchannelpp
    main.cpp
    test_close.cpp
    test_custom_json.cpp
    test_errors.cpp
    test_messages.cpp
    test_qwebchannel.cpp
    test_signals.cpp
    )
target_link_libraries(tst_webchannelpp PRIVATE
    webchannelpp::webchannelpp
    doctest::doctest
    )
if (MSVC)
    target_compile_options(tst_webchannelpp PRIVATE /W4 /bigobj)
else()
    target_compile_options(tst_webchannelpp PRIVATE -Wall -Wextra -pedantic)
endif()

add_test(NAME tst_webchannelpp COMMAND tst_webchannelpp)

# The asio transport talks to a server on a local TCP port
option(WEBCHANNELPP_ASIO_TESTS "Build the test of the asio transport" ON)
if (WEBCHANNELPP_ASIO_TESTS)
    find_path(WEBCHANNELPP_ASIO_INCLUDE_DIR asio.hpp)
    if (NOT WEBCHANNELPP_ASIO_INCLUDE_DIR)
        include(FetchContent)
        FetchContent_Declare(asio
            URL https://github.com/chriskohlhoff/asio/archive/refs/tags/asio-1-39-0.tar.gz
            URL_HASH SHA256=cc27087fad4b6d85c6b8e4c896c57144b417cfc5a5eab9e204565f51adaec1de
            )
        FetchContent_MakeAvailable(asio)
        set(WEBCHANNELPP_ASIO_INCLUDE_DIR "${asio_SOURCE_DIR}/include")
    endif()
    find_package(Threads REQUIRED)

    add_executable(tst_webchannelpp_asio
        main.cpp
        test_asio_transport.cpp
        )
    target_include_directories(tst_webchannelpp_asio SYSTEM PRIVATE
        "${WEBCHANNELPP_ASIO_INCLUDE_DIR}")
    target_link_libraries(tst_webchannelpp_asio PRIVATE
        webchannelpp::webchannelpp
        doctest::doctest
        Threads::Threads
        $<$<PLATFORM_ID:Windows>:ws2_32>
        $<$<PLATFORM_ID:Windows>:mswsock>
        )
    if (MSVC)
        target_compile_options(tst_webchannelpp_asio PRIVATE /W4)
        target_compile_definitions(tst_webchannelpp_asio PRIVATE
            _WIN32_WINNT=0x0A00)
    else()
        target_compile_options(tst_webchannelpp_asio PRIVATE
            -Wall -Wextra -pedantic)
    endif()

    add_test(NAME tst_webchannelpp_asio COMMAND tst_webchannelpp_asio)
endif()
