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
