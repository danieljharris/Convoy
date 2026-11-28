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
  # Prefer libstdc++-13 when present (Convoy + devcontainer); libc++ when Clang-only.
  if(EXISTS /usr/include/c++/13/expected)
    set(_cpp_result_libstdcxx_isystem
      /usr/include/c++/13
      /usr/include/x86_64-linux-gnu/c++/13)
    if(EXISTS /usr/lib/gcc/x86_64-linux-gnu/13/include)
      list(APPEND _cpp_result_libstdcxx_isystem
        /usr/lib/gcc/x86_64-linux-gnu/13/include
        /usr/include/x86_64-linux-gnu)
    endif()
    target_include_directories(cpp-result SYSTEM INTERFACE ${_cpp_result_libstdcxx_isystem})
    target_compile_options(cpp-result INTERFACE -stdlib=libstdc++)
    target_link_options(cpp-result INTERFACE -stdlib=libstdc++)
  elseif(EXISTS /usr/include/c++/v1/expected)
    target_compile_options(cpp-result INTERFACE -stdlib=libs++)
    target_link_options(cpp-result INTERFACE -stdlib=libc++ -lc++abi)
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
