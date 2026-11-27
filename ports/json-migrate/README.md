# vcpkg port: `json-migrate`

Overlay port for the Convoy C++ header library.

## Dependencies

- **nlohmann-json** — resolved from the vcpkg registry
- **cpp-result** — sibling overlay port in `ports/cpp-result/` (vendored slim tree under `third_party/cpp-result/`)

With `JSON_MIGRATE_USE_VCPKG_DEPS=ON`, the CMake build uses `find_package` for both instead of embedding vendored copies in the install tree.

## Overlay install (local)

```bash
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh
./vcpkg/vcpkg install json-migrate cpp-result \
  --overlay-ports="$(pwd)/ports" \
  --triplet x64-linux
```

Then consume with CMake:

```cmake
find_package(json-migrate CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE json-migrate::json-migrate)
```