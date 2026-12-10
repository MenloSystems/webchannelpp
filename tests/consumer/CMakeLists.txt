# Builds against an installed WebChannel++, as a user project would
cmake_minimum_required(VERSION 3.14)
project(webchannelpp_consumer LANGUAGES CXX)

find_package(webchannelpp 1.0 REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE webchannelpp::webchannelpp)
