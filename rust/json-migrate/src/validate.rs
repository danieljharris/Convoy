use crate::chain::load_chain_migrations;
use crate::derive_enum::validate_derive_enum_op;
use crate::error::{MigrateError, MigrateResult};
use serde_json::Value;

pub fn validate_migration_shape(migration: &Value) -> MigrateResult<()> {
    for key in ["id", "from_version", "to_version", "ops"] {
        if migration.get(key).is_none() {
            return Err(MigrateError::new(format!("migration missing '{key}'")));
        }
    }
    if !migration.get("ops").map(Value::is_array).unwrap_or(false) {
        return Err(MigrateError::new("migration.ops must be array"));
    }
    Ok(())
}

fn validate_op_shape(op: &Value) -> MigrateResult<()> {
    let kind = op
        .get("op")
        .and_then(Value::as_str)
        .ok_or_else(|| MigrateError::new("op must contain op"))?;
    if kind == "derive_enum" {
        validate_derive_enum_op(op, false)?;
    }
    Ok(())
}

pub fn validate_migration(migration: &Value) -> MigrateResult<Vec<String>> {
    validate_migration_shape(migration)?;
    let mut warnings = Vec::new();
    let ops = migration
        .get("ops")
        .and_then(Value::as_array)
        .ok_or_else(|| MigrateError::new("migration.ops must be array"))?;
    for op in ops {
        validate_op_shape(op)?;
        if op.get("op").and_then(Value::as_str) == Some("derive_enum") {
            warnings.extend(validate_derive_enum_op(op, true)?);
        }
    }
    Ok(warnings)
}

pub fn validate_chain(chain: &Value) -> MigrateResult<()> {
    if !chain.is_object() {
        return Err(MigrateError::new("chain must be object"));
    }
    if chain.get("chain_id").is_none() {
        return Err(MigrateError::new("chain missing chain_id"));
    }
    let migrations = load_chain_migrations(chain)?;
    for migration in migrations {
        validate_migration(&migration)?;
        let from_v = migration
            .get("from_version")
            .and_then(Value::as_i64)
            .ok_or_else(|| MigrateError::new("migration missing from_version"))?;
        let to_v = migration
            .get("to_version")
            .and_then(Value::as_i64)
            .ok_or_else(|| MigrateError::new("migration missing to_version"))?;
        if to_v != from_v + 1 {
            let id = migration.get("id").and_then(Value::as_str).unwrap_or("?");
            return Err(MigrateError::new(format!(
                "migration '{id}' must advance by 1 ({from_v} -> {to_v})"
            )));
        }
    }
    Ok(())
}

pub fn validate_chain_with_warnings(chain: &Value) -> MigrateResult<Vec<String>> {
    if !chain.is_object() {
        return Err(MigrateError::new("chain must be object"));
    }
    if chain.get("chain_id").is_none() {
        return Err(MigrateError::new("chain missing chain_id"));
    }
    let migrations = load_chain_migrations(chain)?;
    let mut all = Vec::new();
    for migration in &migrations {
        all.extend(validate_migration(migration)?);
        let from_v = migration
            .get("from_version")
            .and_then(Value::as_i64)
            .ok_or_else(|| MigrateError::new("migration missing from_version"))?;
        let to_v = migration
            .get("to_version")
            .and_then(Value::as_i64)
            .ok_or_else(|| MigrateError::new("migration missing to_version"))?;
        if to_v != from_v + 1 {
            let id = migration.get("id").and_then(Value::as_str).unwrap_or("?");
            return Err(MigrateError::new(format!(
                "migration '{id}' must advance by 1 ({from_v} -> {to_v})"
            )));
        }
    }
    Ok(all)
}
