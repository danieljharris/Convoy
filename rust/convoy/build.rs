use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

/// Cargo target triple with `-` replaced by `_` (for `CXX_<triple>` style variables).
fn target_env_suffix(triple: &str) -> String {
    triple.replace('-', "_")
}

fn read_nonempty_compiler_env(key: &str) -> Option<String> {
    env::var(key)
        .ok()
        .map(|v| v.trim().to_string())
        .filter(|v| !v.is_empty())
}

/// Resolve the C++ compiler for the Cargo **target** triple (never a host-only default for cross builds).
fn resolve_cxx_compiler(target: &str, host: &str) -> Result<String, String> {
    let target_key = format!("CXX_{}", target_env_suffix(target));
    if let Some(cxx) = read_nonempty_compiler_env(&target_key) {
        return Ok(cxx);
    }

    let is_cross = target != host;

    if !is_cross {
        if let Some(cxx) = read_nonempty_compiler_env("CXX") {
            return Ok(cxx);
        }
        for candidate in ["/usr/bin/g++-13", "/usr/bin/g++"] {
            if Path::new(candidate).exists() {
                return Ok(candidate.to_string());
            }
        }
        return Err(format!(
            "No C++ compiler found for native target `{target}`. \
             Install GCC 13+ (e.g. g++-13) or set `CXX`."
        ));
    }

    if let Some(cxx) = read_nonempty_compiler_env("CXX") {
        eprintln!(
            "cargo:warning=Using CXX={cxx} while cross-compiling to {target}; \
             prefer `{target_key}` for the target toolchain."
        );
        return Ok(cxx);
    }

    if let Some(cxx) = default_cross_compiler(target) {
        if compiler_exists(&cxx) {
            return Ok(cxx);
        }
    }

    Err(format!(
        "No C++ cross-compiler for target `{target}`. \
         Set `{target_key}` to a target `g++` (GCC 13+ recommended), \
         e.g. `aarch64-linux-gnu-g++-13` when building for `aarch64-unknown-linux-gnu`, \
         and install the matching `g++-*-linux-gnu` / `libstdc++-*-dev-cross` packages."
    ))
}

fn compiler_exists(compiler: &str) -> bool {
    if Path::new(compiler).exists() {
        return true;
    }
    Command::new("sh")
        .args(["-c", &format!("command -v {compiler}")])
        .status()
        .map(|s| s.success())
        .unwrap_or(false)
}

fn default_cross_compiler(target: &str) -> Option<String> {
    let candidates: &[&str] = match target {
        "aarch64-unknown-linux-gnu" => &["aarch64-linux-gnu-g++-13", "aarch64-linux-gnu-g++"],
        "armv7-unknown-linux-gnueabihf" => {
            &["arm-linux-gnueabihf-g++-13", "arm-linux-gnueabihf-g++"]
        }
        "x86_64-unknown-linux-gnu" => &["g++-13", "g++"],
        _ => return None,
    };
    candidates
        .iter()
        .find(|c| compiler_exists(c))
        .map(|c| (*c).to_string())
}

/// Directory containing libstdc++.so for the **selected** compiler (if any).
fn libstdcxx_search_dir(compiler: &str) -> Option<PathBuf> {
    let output = Command::new(compiler)
        .arg("-print-file-name=libstdc++.so")
        .output()
        .ok()?;
    if !output.status.success() {
        return None;
    }
    let path = String::from_utf8_lossy(&output.stdout).trim().to_string();
    if path.is_empty() || path == "libstdc++.so" {
        return None;
    }
    Path::new(&path).parent().map(Path::to_path_buf)
}

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR"));
    let target = env::var("TARGET").expect("TARGET");
    let host = env::var("HOST").expect("HOST");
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

    let cxx = resolve_cxx_compiler(&target, &host).unwrap_or_else(|msg| panic!("{msg}"));

    let mut build = cc::Build::new();
    build
        .target(&target)
        .host(&host)
        .cpp(true)
        .std("c++23")
        .compiler(&cxx)
        .file(manifest_dir.join("cpp/convoy_ffi.cpp"))
        .include(&include)
        .include(&nlohmann)
        .include(&cpp_result)
        .include(manifest_dir.join("cpp"));

    build.flag_if_supported("-Wno-unused-parameter");

    let ar_key = format!("AR_{}", target_env_suffix(&target));
    if let Some(ar) = read_nonempty_compiler_env(&ar_key) {
        build.archiver(ar);
    } else if target == host {
        if let Some(ar) = read_nonempty_compiler_env("AR") {
            build.archiver(ar);
        }
    }

    build.compile("convoy_ffi");

    if let Some(dir) = libstdcxx_search_dir(&cxx) {
        println!("cargo:rustc-link-search=native={}", dir.display());
    }
    println!("cargo:rustc-link-lib=dylib=stdc++");

    println!("cargo:rerun-if-changed=cpp/convoy_ffi.cpp");
    println!("cargo:rerun-if-changed=cpp/convoy_ffi.h");
    println!(
        "cargo:rerun-if-changed={}",
        include.join("convoy.hpp").display()
    );
    println!("cargo:rerun-if-env-changed=CXX");
    println!(
        "cargo:rerun-if-env-changed=CXX_{}",
        target_env_suffix(&target)
    );
}
