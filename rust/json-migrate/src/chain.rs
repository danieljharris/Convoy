use crate::apply::apply_migration_doc;
use crate::error::{MigrateError, MigrateResult};
use serde_json::Value;

pub fn load_chain_migrations(chain: &Value) -> MigrateResult<Vec<Value>> {
    let migrations = chain
        .get("migrations")
        .and_then(Value::as_array)
        .ok_or_else(|| MigrateError::new("chain.migrations must be array"))?;
    let mut list: Vec<Value> = migrations.clone();
    list.sort_by_key(|m| m.get("from_version").and_then(Value::as_i64).unwrap_or(-1));
    Ok(list)
}

pub fn plan_chain(chain: &Value, from_version: i64, to_version: i64) -> MigrateResult<Vec<Value>> {
    if from_version == to_version {
        return Ok(Vec::new());
    }
    if from_version > to_version {
        return Err(MigrateError::new("downgrades are not supported"));
    }
    let migrations = load_chain_migrations(chain)?;
    let mut plan = Vec::new();
    let mut current = from_version;
    while current < to_version {
        let step = migrations
            .iter()
            .find(|m| m.get("from_version").and_then(Value::as_i64) == Some(current))
            .ok_or_else(|| MigrateError::new(format!("no migration from version {current}")))?;
        let next = step
            .get("to_version")
            .and_then(Value::as_i64)
            .ok_or_else(|| MigrateError::new("migration missing to_version"))?;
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

pub fn migrate_chain(
    input: Value,
    chain: &Value,
    from_version: i64,
    to_version: i64,
) -> MigrateResult<Value> {
    if !(input.is_object() || input.is_array()) {
        return Err(MigrateError::new("document must be object or array"));
    }
    let plan = plan_chain(chain, from_version, to_version)?;
    let mut working = input;
    for migration in plan {
        working = apply_migration_doc(working, &migration)?;
    }
    Ok(working)
}

pub fn migrate_chain_atomic(
    input: &Value,
    chain: &Value,
    from_version: i64,
    to_version: i64,
) -> MigrateResult<Value> {
    migrate_chain(input.clone(), chain, from_version, to_version)
}
