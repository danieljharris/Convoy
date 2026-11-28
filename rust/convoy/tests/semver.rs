use convoy::{merge_migration_steps, MigrateOptions, MigrationEngine};
use serde_json::json;

#[test]
fn semver_chain_via_ffi() {
    let engine = MigrationEngine::new();
    let catalog = json!([
        {
            "fromVersion": "2.0.0",
            "toVersion": "2.1.0",
            "ops": [{"op": "set", "path": "/tier", "value": "beta"}]
        }
    ]);
    let input = json!({ "version": "2.0.0", "tier": "alpha" });
    let output = engine
        .migrate_atomic(&input, &catalog, MigrateOptions::default())
        .expect("semver migrate");
    assert_eq!(output["version"], "2.1.0");
    assert_eq!(output["tier"], "beta");
}

#[test]
fn semver_options_string_override() {
    let engine = MigrationEngine::new();
    let catalog = json!([
        {
            "fromVersion": "1.0.0",
            "toVersion": "1.1.0",
            "ops": []
        },
        {
            "fromVersion": "1.1.0",
            "toVersion": "2.0.0",
            "ops": [{"op": "set", "path": "/major", "value": true}]
        }
    ]);
    let input = json!({ "version": "1.0.0" });
    let opts = MigrateOptions {
        to_version_string: Some("1.1.0".to_string()),
        ..Default::default()
    };
    let output = engine
        .migrate_atomic(&input, &catalog, opts)
        .expect("partial semver target");
    assert_eq!(output["version"], "1.1.0");
    assert!(output.get("major").is_none());
}

#[test]
fn merge_semver_steps_sorted() {
    let merged = merge_migration_steps(vec![
        json!({"fromVersion": "1.2.0", "toVersion": "1.3.0", "ops": []}),
        json!({"fromVersion": "1.0.0", "toVersion": "1.1.0", "ops": []}),
    ])
    .expect("merge semver");
    assert_eq!(merged[0]["fromVersion"], "1.0.0");
    assert_eq!(merged[1]["fromVersion"], "1.2.0");
}
