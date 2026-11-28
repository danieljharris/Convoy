use std::process::Command;

#[test]
fn migrations_match_json_schema() {
    let manifest = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
    let root = manifest.join("../..");
    let script = root.join("scripts/validate-migrations-schema.sh");
    let status = Command::new("bash")
        .arg(&script)
        .current_dir(&root)
        .status()
        .expect("run schema validation script");
    assert!(status.success(), "schema validation failed");
}
