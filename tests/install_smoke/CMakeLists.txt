cmake_minimum_required(VERSION 3.20)
project(install_smoke_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(json-migrate CONFIG REQUIRED)

add_executable(install_smoke_consumer consumer.cpp)
target_link_libraries(install_smoke_consumer PRIVATE json-migrate::json-migrate)