cmake_minimum_required(VERSION 3.20)
project(cpp-result LANGUAGES CXX VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  set(CMAKE_CXX_EXTENSIONS OFF)
else()
  set(CMAKE_CXX_EXTENSIONS ON)
endif()

add_library(cpp-result INTERFACE)
add_library(cpp-result::cpp-result ALIAS cpp-result)
target_include_directories(cpp-result INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(cpp-result INTERFACE cxx_std_23)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND UNIX AND NOT APPLE)
  if(EXISTS /usr/include/c++/v1/expected)
    target_compile_options(cpp-result INTERFACE -stdlib=libs++)
    target_link_options(cpp-result INTERFACE -stdlib=libc++ -lc++abi)
  elseif(EXISTS /usr/include/c++/13/expected)
    target_include_directories(cpp-result SYSTEM INTERFACE
      /usr/include/c++/13
      /usr/include/x86_64-linux-gnu/c++/13)
    target_compile_options(cpp-result INTERFACE -stdlib=libstdc++)
    target_link_options(cpp-result INTERFACE -stdlib=libstdc++)
  endif()
endif()

include(GNUInstallDirs)
install(DIRECTORY include/result DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS cpp-result EXPORT cpp-result-targets)
