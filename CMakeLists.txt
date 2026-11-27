cmake_minimum_required(VERSION 3.20)

if(CMAKE_CXX_COMPILER MATCHES "clang\\+\\+" AND UNIX AND NOT APPLE AND EXISTS /usr/include/c++/13/expected)
  set(CMAKE_CXX_FLAGS_INIT "-stdlib=libstdc++")
  set(_clang_link "-stdlib=libstdc++")
  if(EXISTS /usr/lib/gcc/x86_64-linux-gnu/13/libstdc++.so)
    set(_clang_link "${_clang_link} -L/usr/lib/gcc/x86_64-linux-gnu/13")
  endif()
  set(CMAKE_EXE_LINKER_FLAGS_INIT "${_clang_link}")
  set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_clang_link}")
endif()

project(json-migrate VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND UNIX AND NOT APPLE)
  if(EXISTS /usr/include/c++/13/expected)
    # libstdc++ <expected> requires __cpp_concepts >= 202002L; Clang may report 201907L.
    add_compile_options(-D__cpp_concepts=202002L)
    add_compile_options(-nostdinc++ -stdlib=libstdc++ -isystem/usr/include
      -isystem/usr/include/c++/13 -isystem/usr/include/x86_64-linux-gnu/c++/13)
    add_link_options(-stdlib=libstdc++)
    if(EXISTS /usr/lib/gcc/x86_64-linux-gnu/13/libstdc++.so)
      link_directories(/usr/lib/gcc/x86_64-linux-gnu/13)
    endif()
  endif()
endif()

option(JSON_MIGRATE_USE_VCPKG_DEPS "Use find_package for nlohmann_json and cpp-result" OFF)

if(JSON_MIGRATE_USE_VCPKG_DEPS)
  find_package(nlohmann_json CONFIG REQUIRED)
  find_package(cpp-result CONFIG REQUIRED)
else()
  add_subdirectory(third_party/cpp-result)

  add_library(nlohmann_json INTERFACE)
  add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
  target_include_directories(nlohmann_json INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann/include>
    $<INSTALL_INTERFACE:include>)
endif()

add_library(json-migrate INTERFACE)
add_library(json-migrate::json-migrate ALIAS json-migrate)
target_include_directories(json-migrate INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(json-migrate INTERFACE cpp-result::cpp-result nlohmann_json::nlohmann_json)
target_compile_features(json-migrate INTERFACE cxx_std_20)

option(JSON_MIGRATE_BUILD_EXAMPLES "Build examples" ON)
if(JSON_MIGRATE_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

option(JSON_MIGRATE_BUILD_TESTS "Build tests" ON)
if(JSON_MIGRATE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

include(GNUInstallDirs)
install(DIRECTORY include/json_migrate DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(JSON_MIGRATE_USE_VCPKG_DEPS)
  install(TARGETS json-migrate EXPORT json-migrate-targets)
else()
  install(DIRECTORY third_party/nlohmann/include/nlohmann DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(TARGETS json-migrate nlohmann_json cpp-result EXPORT json-migrate-targets)
endif()
install(EXPORT json-migrate-targets
  FILE json-migrate-targets.cmake
  NAMESPACE json-migrate::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/json-migrate)

include(CMakePackageConfigHelpers)
configure_package_config_file(
  cmake/json-migrate-config.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/json-migrate-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/json-migrate)
write_basic_package_version_file(
  json-migrate-config-version.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/json-migrate-config.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/json-migrate-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/json-migrate)