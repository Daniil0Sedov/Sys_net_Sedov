cmake_minimum_required(VERSION 3.12)
project(hw_5_12_chat CXX)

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

find_package(Threads REQUIRED)

add_executable(server
    server.cpp
)
target_link_libraries(server PRIVATE Threads::Threads)

add_executable(server_poll
    server_poll.cpp
)

add_executable(client
    client.cpp
)
target_link_libraries(client PRIVATE Threads::Threads)

if(WIN32)
    target_link_libraries(server PRIVATE ws2_32)
    target_link_libraries(server_poll PRIVATE ws2_32)
    target_link_libraries(client PRIVATE ws2_32)
endif()
