cmake_minimum_required(VERSION 3.20)
project(FastIndexer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(FastIndexer FastIndexer.cpp fidx_api.cpp Impl.cpp)
if(MSVC)
    target_compile_options(FastIndexer PRIVATE /W4 /permissive-)
else()
    target_compile_options(FastIndexer PRIVATE -Wall -Wextra -Wpedantic)
endif()