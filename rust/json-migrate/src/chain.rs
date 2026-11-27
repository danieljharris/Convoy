use crate::error::{MigrateError, MigrateResult};
use crate::pointer;
use serde_json::Value;

pub fn migration_from_version(migration: &Value) -> MigrateResult<i64> {
    migration
        .get("fromVersion")
        .and_then(Value::as_i64)
        .ok_or_else(|| MigrateError::new("migration missing fromVersion"))
}

pub fn migration_to_version(migration: &Value) -> MigrateResult<i64> {
    migration
        .get("toVersion")
        .and_then(Value::as_i64)
        .ok_or_else(|| MigrateError::new("migration missing toVersion"))
}

pub fn load_migrations(migrations: &Value) -> MigrateResult<Vec<Value>> {
    migrations
        .as_array()
        .map(|a| a.clone())
        .ok_or_else(|| MigrateError::new("migrations must be a JSON array"))
}

pub fn plan_chain(migrations: &Value, from_version: i64, to_version: i64) -> MigrateResult<Vec<Value>> {
    if from_version == to_version {
        return Ok(Vec::new());
    }
    if from_version > to_version {
        return Err(MigrateError::new("downgrades are not supported"));
    }
    let arr = load_migrations(migrations)?;
    let mut plan = Vec::new();
    let mut current = from_version;
    while current < to_version {
        let step = arr
            .iter()
            .find(|m| m.get("fromVersion").and_then(Value::as_i64) == Some(current))
            .ok_or_else(|| MigrateError::new(format!("no migration from version {current}")))?;
        let next = migration_to_version(step)?;
        if next <= current {
            return Err(MigrateError::new(format!(
                "non-incremental migration {current} -> {next}"
            )));
        }
        plan.push(step.clone());
        current = next;
    }
    if current != to_version {
        return Err(MigrateError::new(format!(
            "chain does not reach target version {to_version}"
        )));
    }
    Ok(plan)
}

pub fn bump_document_version(doc: &mut Value, version_path: &str, to_version: i64) -> MigrateResult<()> {
    pointer::set_at(doc, version_path, Value::from(to_version))
}