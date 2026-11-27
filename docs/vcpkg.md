# vcpkg

Overlay port: `ports/json-migrate/` (depends on overlay `ports/cpp-result/`).

## Local overlay install

```bash
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh
./vcpkg/vcpkg install json-migrate cpp-result \
  --overlay-ports="$(pwd)/ports" \
  --triplet x64-linux
```

Set `CXX=g++-13` when building the port on Linux.

## CMake consumer

```cmake
find_package(json-migrate CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE json-migrate::json-migrate)
```

With `JSON_MIGRATE_USE_VCPKG_DEPS=ON`, the upstream CMake build uses `find_package` for `nlohmann_json` and `cpp-result` instead of vendored trees.