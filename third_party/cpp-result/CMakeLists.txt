cmake_minimum_required(VERSION 3.20)
project(cpp-result LANGUAGES CXX VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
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
target_compile_features(cpp-result INTERFACE cxx_std_20)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND UNIX AND NOT APPLE)
  if(EXISTS /usr/include/c++/13/expected)
    target_compile_options(cpp-result INTERFACE
      -nostdinc++
      -stdlib=libstdc++
      -isystem/usr/include/c++/13
      -isystem/usr/include/x86_64-linux-gnu/c++/13)
    target_link_options(cpp-result INTERFACE -stdlib=libstdc++)
    if(EXISTS /usr/lib/gcc/x86_64-linux-gnu/13/libstdc++.so)
      target_link_directories(cpp-result INTERFACE /usr/lib/gcc/x86_64-linux-gnu/13)
    endif()
  endif()
endif()

include(GNUInstallDirs)
install(DIRECTORY include/result DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS cpp-result EXPORT cpp-result-targets)
install(EXPORT cpp-result-targets
  FILE cpp-result-targets.cmake
  NAMESPACE cpp-result::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp-result)

include(CMakePackageConfigHelpers)
configure_package_config_file(
  cmake/cpp-result-config.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/cpp-result-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp-result)
write_basic_package_version_file(
  cpp-result-config-version.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/cpp-result-config.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/cpp-result-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp-result)