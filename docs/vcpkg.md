# vcpkg

Overlay port: `ports/convoy/` (depends on overlay `ports/cpp-result/`).

## Local overlay install

```bash
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh
./vcpkg/vcpkg install convoy cpp-result \
  --overlay-ports="$(pwd)/ports" \
  --triplet x64-linux
```

Set `CXX=g++-13` when building the port on Linux.

## CMake consumer

```cmake
find_package(convoy CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE convoy::convoy)
```

With `CONVOY_USE_VCPKG_DEPS=ON`, the upstream CMake build uses `find_package` for `nlohmann_json` and `cpp-result` instead of vendored trees.