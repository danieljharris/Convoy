use std::env;
use std::path::PathBuf;

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR"));
    let repo_root = manifest_dir.join("../..");
    let include = repo_root.join("include");
    let nlohmann = repo_root.join("third_party/nlohmann/include");
    let cpp_result = repo_root.join("third_party/cpp-result/include");

    for path in [&include, &nlohmann, &cpp_result] {
        if !path.exists() {
            panic!(
                "Convoy C++ sources not found at {}. \
                 Depend on this crate via git with path \"rust/convoy\" from the Convoy repository.",
                path.display()
            );
        }
    }

    let mut build = cc::Build::new();
    if let Ok(cxx) = env::var("CXX") {
        build.compiler(cxx);
    } else if PathBuf::from("/usr/bin/g++-13").exists() {
        build.compiler("g++-13");
    }

    build
        .cpp(true)
        .std("c++23")
        .file(manifest_dir.join("cpp/convoy_ffi.cpp"))
        .include(&include)
        .include(&nlohmann)
        .include(&cpp_result)
        .include(manifest_dir.join("cpp"));

    build.flag_if_supported("-Wno-unused-parameter");

    build.compile("convoy_ffi");

    if let Ok(entries) = std::fs::read_dir("/usr/lib/gcc/x86_64-linux-gnu") {
        for entry in entries.flatten() {
            let lib = entry.path().join("libstdc++.so");
            if lib.exists() {
                println!(
                    "cargo:rustc-link-search=native={}",
                    entry.path().display()
                );
                break;
            }
        }
    }
    println!("cargo:rustc-link-lib=dylib=stdc++");

    println!("cargo:rerun-if-changed=cpp/convoy_ffi.cpp");
    println!("cargo:rerun-if-changed=cpp/convoy_ffi.h");
    println!("cargo:rerun-if-changed={}", include.join("convoy.hpp").display());
}