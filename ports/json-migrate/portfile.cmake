vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

set(SOURCE_PATH "${CURRENT_PORT_DIR}/../..")

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        "-DJSON_MIGRATE_BUILD_TESTS=OFF"
        "-DJSON_MIGRATE_USE_VCPKG_DEPS=ON"
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME json-migrate CONFIG_PATH lib/cmake/json-migrate)
file(WRITE "${CURRENT_PACKAGES_DIR}/share/json-migrate/json-migrate-vcpkg.marker" "")

file(INSTALL "${SOURCE_PATH}/LICENSE" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}" RENAME copyright)