use convoy::{MigrateOptions, MigrationEngine};
use serde_json::json;

#[test]
fn with_version_path_bumps_schema_not_app_version() {
    let engine = MigrationEngine::with_version_path("/schemaVersion");
    let catalog = json!([{
        "fromVersion": 0,
        "toVersion": 1,
        "ops": [{ "op": "set", "path": "/payload", "value": true }]
    }]);
    let input = json!({ "version": 99, "schemaVersion": 0 });
    let output = engine
        .migrate_atomic(&input, &catalog, MigrateOptions::default())
        .expect("migrate");
    assert_eq!(output["version"], 99);
    assert_eq!(output["schemaVersion"], 1);
    assert_eq!(output["payload"], true);
}
