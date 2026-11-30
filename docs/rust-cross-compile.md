# Rust crate: targets and cross-compilation

The `convoy` crate links a single C++23 FFI object (`cpp/convoy_ffi.cpp`) built by `build.rs` via the [`cc`](https://crates.io/crates/cc) crate. The C++ migration engine itself is unchanged; only the **build** must use a compiler and C++ runtime for the Cargo **target**, not the build host.

## Supported / validated targets

| Cargo target | Verified in | Notes |
|--------------|-------------|--------|
| Host default (`x86_64-unknown-linux-gnu` on Ubuntu CI) | CI `rust` job | Full `cargo test`, clippy, rustfmt |
| `aarch64-unknown-linux-gnu` | CI `rust-aarch64` job | **Compile/link only** (`cargo check --tests`); binaries are not executed on the x86_64 runner |

Other Linux GNU triples may work with an appropriate cross `g++`, but only the rows above are exercised in CI unless noted in release notes.

## Toolchain requirements

- **GCC 13+** (or equivalent with **C++23** support) for the **target** architecture.
- Native Linux: `g++-13` and `libstdc++-13-dev`.
- AArch64 cross on Debian/Ubuntu: `gcc-aarch64-linux-gnu`, `g++-aarch64-linux-gnu`, and `libstdc++-13-dev-arm64-cross` (package names may vary slightly by distribution).

## Cargo / environment variables

`build.rs` resolves the C++ compiler in this order:

1. `CXX_<target>` with dashes replaced by underscores — e.g. `CXX_aarch64_unknown_linux_gnu` for `aarch64-unknown-linux-gnu`.
2. **Native only:** `CXX`, then `/usr/bin/g++-13` or `/usr/bin/g++`.
3. **Cross:** optional default names such as `aarch64-linux-gnu-g++-13` if on `PATH`.
4. Otherwise the build fails with an explicit error (no silent fallback to the host `g++`).

Archiver (optional): `AR_<target>` or `AR` on native builds.

Final Rust links also need a **target linker**. Configure via `.cargo/config.toml` or environment:

```toml
[target.aarch64-unknown-linux-gnu]
linker = "aarch64-linux-gnu-gcc-13"
```

Or:

```bash
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc-13
```

`libstdc++` search paths are derived from the **selected target `g++`** (`-print-file-name=libstdc++.so`), not from hard-coded host directories.

## Example: AArch64 GNU Linux

```bash
rustup target add aarch64-unknown-linux-gnu
# Debian/Ubuntu
sudo apt-get install -y gcc-aarch64-linux-gnu g++-aarch64-linux-gnu libstdc++-13-dev-arm64-cross

export CXX_aarch64_unknown_linux_gnu=aarch64-linux-gnu-g++-13
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc-13

cd rust/convoy
cargo check --target aarch64-unknown-linux-gnu --tests
```

To run tests on AArch64 hardware or under QEMU user emulation, use the same variables on that environment and run `cargo test --target aarch64-unknown-linux-gnu`. CI does **not** run AArch64 tests unless a runner can execute them.

See also [rust-api.md](rust-api.md) and [testing.md](testing.md).