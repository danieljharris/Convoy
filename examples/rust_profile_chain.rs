use json_migrate::{pointer, MigrationEngine, MigrateResult};
use serde_json::{json, Value};

const STEP_1: &str = include_str!("migrations/profile-1-to-2.json");
const STEP_2: &str = include_str!("migrations/profile-2-to-3.json");

fn conformance_inc(doc: &mut Value, op: &Value) -> MigrateResult<()> {
    let path = op
        .get("args")
        .and_then(Value::as_object)
        .and_then(|a| a.get("path"))
        .and_then(Value::as_str)
        .ok_or_else(|| json_migrate::MigrateError::new("conformance_inc missing args.path"))?;
    let current = pointer::get_value(doc, path)?;
    let n = current
        .as_i64()
        .ok_or_else(|| json_migrate::MigrateError::new("conformance_inc: integer required"))?;
    pointer::set_at(doc, path, Value::from(n + 1))
}

fn load_migration_chain() -> Result<Value, Box<dyn std::error::Error>> {
    let step_1: Value = serde_json::from_str(STEP_1)?;
    let step_2: Value = serde_json::from_str(STEP_2)?;
    Ok(Value::Array(vec![step_1, step_2]))
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let migrations = load_migration_chain()?;
    let input = json!({
        "version": 1,
        "profile": {
            "displayName": "Alex",
            "legacyTheme": "standard",
            "accentHint": "warm",
            "visitCount": 4
        },
        "prefs": {},
        "extras": { "note~draft": true }
    });
    let snapshot = input.clone();
    let engine = MigrationEngine::new();
    engine.register_handler("conformance_inc", conformance_inc);
    let output = engine.migrate_atomic(&input, &migrations, 1, 3)?;
    println!("{}", serde_json::to_string_pretty(&output)?);
    assert_eq!(input, snapshot);
    Ok(())
}