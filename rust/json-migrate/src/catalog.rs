use crate::chain::migration_to_version;
use crate::error::{migrate_err, MigrateResult};
use crate::pointer;
use serde_json::Value;

/// Normalize a catalog to a plain array of migration steps.
pub fn migrations_steps_array(catalog: &Value) -> MigrateResult<Value> {
    if let Some(arr) = catalog.as_array() {
        return Ok(Value::Array(arr.clone()));
    }
    if let Some(obj) = catalog.as_object() {
        if let Some(steps) = obj.get("steps") {
            if !steps.is_array() {
                return Err(migrate_err("migrations.steps must be a JSON array"));
            }
            return Ok(steps.clone());
        }
        if obj.contains_key("fromVersion")
            && obj.contains_key("toVersion")
            && obj.contains_key("ops")
        {
            return Ok(Value::Array(vec![catalog.clone()]));
        }
    }
    Err(migrate_err(
        "migrations must be a step array, {\"steps\":[...]}, or one step object",
    ))
}

pub fn merge_migration_steps(mut steps: Vec<Value>) -> MigrateResult<Value> {
    if steps.is_empty() {
        return Ok(Value::Array(vec![]));
    }
    steps.sort_by_key(|s| {
        s.get("fromVersion")
            .and_then(Value::as_i64)
            .unwrap_or(i64::MIN)
    });
    let mut merged = Vec::new();
    for step in steps {
        let from_v = step
            .get("fromVersion")
            .and_then(Value::as_i64)
            .ok_or_else(|| migrate_err("migration missing fromVersion"))?;
        if merged
            .iter()
            .any(|m: &Value| m.get("fromVersion").and_then(Value::as_i64) == Some(from_v))
        {
            return Err(migrate_err(format!(
                "duplicate migration fromVersion {from_v}"
            )));
        }
        merged.push(step);
    }
    Ok(Value::Array(merged))
}

/// Missing version pointer → `0`; present non-integer → error.
pub fn read_document_version(doc: &Value, version_path: &str) -> MigrateResult<i64> {
    match pointer::get_value(doc, version_path) {
        Ok(v) => v
            .as_i64()
            .ok_or_else(|| migrate_err("document version must be an integer")),
        Err(_) => Ok(0),
    }
}

pub fn chain_latest_version(steps_array: &Value) -> MigrateResult<i64> {
    let arr = steps_array
        .as_array()
        .filter(|a| !a.is_empty())
        .ok_or_else(|| migrate_err("migrations chain is empty"))?;
    let mut latest = 0_i64;
    for m in arr {
        let to_v = migration_to_version(m)?;
        latest = latest.max(to_v);
    }
    Ok(latest)
}
