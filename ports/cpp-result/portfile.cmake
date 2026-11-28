vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

# Header-only INTERFACE library: install release package config only.
set(VCPKG_BUILD_TYPE release)

set(SOURCE_PATH "${CURRENT_PORT_DIR}/../../third_party/cpp-result")

vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME cpp-result CONFIG_PATH lib/cmake/cpp-result)

if(EXISTS "${SOURCE_PATH}/LICENSE")
  file(INSTALL "${SOURCE_PATH}/LICENSE" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}" RENAME copyright)
else()
  file(INSTALL "${SOURCE_PATH}/../../LICENSE" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}" RENAME copyright)
endif()