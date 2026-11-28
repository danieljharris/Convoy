vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

set(SOURCE_PATH "${CURRENT_PORT_DIR}/../..")

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        "-DCONVOY_BUILD_TESTS=OFF"
        "-DCONVOY_USE_VCPKG_DEPS=ON"
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME convoy CONFIG_PATH lib/cmake/convoy)
file(WRITE "${CURRENT_PACKAGES_DIR}/share/convoy/convoy-vcpkg.marker" "")

file(INSTALL "${SOURCE_PATH}/LICENSE" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}" RENAME copyright)