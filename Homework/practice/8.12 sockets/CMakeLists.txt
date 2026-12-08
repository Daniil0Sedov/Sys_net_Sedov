cmake_minimum_required(VERSION 3.12)
project(hw_8_12_oop_sockets CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    include_directories(AFTER "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
    if(WIN32)
        add_compile_options(/W4 /permissive- /WX)
    else()
        add_compile_options(-Wall -Wextra -Wpedantic -Werror)
    endif()
endif()

add_library(tcp_socket STATIC
    tcp_socket.cpp
    tcp_socket.hpp
)

if(WIN32)
    target_link_libraries(tcp_socket PRIVATE ws2_32)
endif()

add_executable(server
    server.cpp
)
target_link_libraries(server PRIVATE tcp_socket)

add_executable(client
    client.cpp
)
target_link_libraries(client PRIVATE tcp_socket)
