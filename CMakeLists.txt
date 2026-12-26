cmake_minimum_required(VERSION 3.16)
project(FileCompressionTool VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(compressor main.cpp)

if(MSVC)
    target_compile_options(compressor PRIVATE /W4 /utf-8)
    target_compile_definitions(compressor PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(compressor PRIVATE -Wall -Wextra)
endif()
