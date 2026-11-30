use convoy::{MigrateOptions, MigrationEngine};
use serde_json::json;

#[test]
fn migrate_atomic_leaves_input_unchanged_after_op_failure() {
    let engine = MigrationEngine::new();
    let catalog = json!([{
        "fromVersion": 0,
        "toVersion": 1,
        "ops": [
            { "op": "set", "path": "/y", "value": 2 },
            { "op": "remove", "path": "/missing" }
        ]
    }]);
    let input = json!({ "version": 0, "y": 1 });
    let before = input.clone();
    let err = engine
        .migrate_atomic(&input, &catalog, MigrateOptions::default())
        .unwrap_err();
    assert!(!err.is_empty(), "expected error message");
    assert_eq!(input, before, "input must be unchanged on failure");
    assert_eq!(input, json!({ "version": 0, "y": 1 }));
}
