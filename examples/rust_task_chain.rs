use convoy::{merge_migration_steps, MigrateOptions, MigrationEngine, MigrateResult};
use serde_json::{json, Value};

const STEP_0: &str = include_str!("migrations/task-0-to-1.json");
const STEP_1: &str = include_str!("migrations/task-1-to-2.json");

fn conformance_inc(doc: &mut Value, op: &Value) -> MigrateResult<()> {
    let path = op
        .get("args")
        .and_then(Value::as_object)
        .and_then(|a| a.get("path"))
        .and_then(Value::as_str)
        .ok_or_else(|| convoy::migrate_err("conformance_inc missing args.path"))?;
    let current = doc
        .pointer(path)
        .ok_or_else(|| convoy::migrate_err("conformance_inc: path not found"))?;
    let n = current
        .as_i64()
        .ok_or_else(|| convoy::migrate_err("conformance_inc: integer required"))?;
    if let Some(target) = doc.pointer_mut(path) {
        *target = Value::from(n + 1);
        Ok(())
    } else {
        Err(convoy::migrate_err("conformance_inc: path not found"))
    }
}

fn load_steps_from_embedded_files() -> Result<Value, Box<dyn std::error::Error>> {
    let step_0: Value = serde_json::from_str(STEP_0)?;
    let step_1: Value = serde_json::from_str(STEP_1)?;
    Ok(merge_migration_steps(vec![step_0, step_1])?)
}

fn load_steps_from_catalog_file() -> Result<Value, Box<dyn std::error::Error>> {
    let catalog = serde_json::from_str::<Value>(include_str!("migrations/task-chain.json"))?;
    Ok(convoy::migrations_steps_array(&catalog)?)
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let use_catalog = std::env::args().nth(1).as_deref() == Some("--catalog");
    let catalog = if use_catalog {
        load_steps_from_catalog_file()?
    } else {
        load_steps_from_embedded_files()?
    };

    let input = json!({
        "version": 0,
        "id": "task-1",
        "title": "Ship release",
        "legacyPriority": "urgent",
        "contextHint": "customer",
        "openCount": 3,
        "workspace": {},
        "extras": { "note~draft": true }
    });
    let snapshot = input.clone();
    let engine = MigrationEngine::new();
    engine.register_handler("conformance_inc", Box::new(conformance_inc));
    let output = engine.migrate_atomic(&input, &catalog, MigrateOptions::default())?;
    println!("{}", serde_json::to_string_pretty(&output)?);
    assert_eq!(input, snapshot);
    Ok(())
}