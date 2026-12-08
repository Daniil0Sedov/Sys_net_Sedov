cmake_minimum_required(VERSION 3.12)
project(hw_8_12_tftp CXX)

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

set(FILES_PATH "R\"(${CMAKE_CURRENT_SOURCE_DIR}/files)\"")

add_executable(server_tftp
    server.cpp
)

target_compile_definitions(server_tftp PRIVATE FILES_PATH=${FILES_PATH})

if(WIN32)
    target_link_libraries(server_tftp PRIVATE ws2_32)
endif()
