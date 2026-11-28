use crate::catalog::migrations_steps_array;
use crate::chain::{migration_from_version, migration_to_version};
use crate::custom::MigrationRegistry;
use crate::derive_enum::validate_derive_enum_op;
use crate::error::{migrate_err, MigrateResult};
use serde_json::Value;
use std::collections::{BTreeSet, HashMap};

pub fn validate_migration_shape(migration: &Value) -> MigrateResult<()> {
    for key in ["fromVersion", "toVersion", "ops"] {
        if migration.get(key).is_none() {
            return Err(migrate_err(format!("migration missing '{key}'")));
        }
    }
    if !migration.get("ops").map(Value::is_array).unwrap_or(false) {
        return Err(migrate_err("migration.ops must be array"));
    }
    Ok(())
}

fn validate_op_shape(op: &Value) -> MigrateResult<()> {
    let kind = op
        .get("op")
        .and_then(Value::as_str)
        .ok_or_else(|| migrate_err("op must contain op"))?;
    if kind == "derive_enum" {
        validate_derive_enum_op(op, false)?;
    }
    if kind == "custom" && op.get("handler").is_none() {
        return Err(migrate_err("custom op missing handler"));
    }
    Ok(())
}

pub fn validate_migration(migration: &Value) -> MigrateResult<Vec<String>> {
    validate_migration_shape(migration)?;
    let mut warnings = Vec::new();
    let ops = migration
        .get("ops")
        .and_then(Value::as_array)
        .ok_or_else(|| migrate_err("migration.ops must be array"))?;
    for op in ops {
        validate_op_shape(op)?;
        if op.get("op").and_then(Value::as_str) == Some("derive_enum") {
            warnings.extend(validate_derive_enum_op(op, true)?);
        }
    }
    Ok(warnings)
}

pub fn validate_custom_handlers(migration: &Value) -> MigrateResult<()> {
    let ops = migration
        .get("ops")
        .and_then(Value::as_array)
        .ok_or_else(|| migrate_err("migration.ops must be array"))?;
    for op in ops {
        if op.get("op").and_then(Value::as_str) != Some("custom") {
            continue;
        }
        let handler = op
            .get("handler")
            .and_then(Value::as_str)
            .ok_or_else(|| migrate_err("custom op missing handler"))?;
        if !MigrationRegistry::contains(handler) {
            return Err(migrate_err(format!("missing handler: {handler}")));
        }
    }
    Ok(())
}

pub fn validate_migrations_structure(migrations: &Value) -> MigrateResult<()> {
    let steps = migrations_steps_array(migrations)?;
    let arr = steps
        .as_array()
        .ok_or_else(|| migrate_err("migrations must be array"))?;
    let mut from_to: HashMap<i64, i64> = HashMap::new();
    let mut from_versions = BTreeSet::new();
    for migration in arr {
        validate_migration(migration)?;
        let from_v = migration_from_version(migration)?;
        let to_v = migration_to_version(migration)?;
        if to_v != from_v + 1 {
            return Err(migrate_err(format!(
                "version gap: migration must advance by 1 ({from_v} -> {to_v})"
            )));
        }
        if from_to.contains_key(&from_v) {
            return Err(migrate_err(format!(
                "cycle: duplicate migration fromVersion {from_v}"
            )));
        }
        from_to.insert(from_v, to_v);
        from_versions.insert(from_v);
    }
    if from_versions.is_empty() {
        return Ok(());
    }
    let min_from = *from_versions.iter().next().unwrap();
    let mut cursor = min_from;
    let mut reachable = BTreeSet::new();
    while let Some(&next) = from_to.get(&cursor) {
        reachable.insert(cursor);
        cursor = next;
    }
    for orphan in from_versions {
        if !reachable.contains(&orphan) {
            return Err(migrate_err(format!(
                "unreachable migration fromVersion {orphan}"
            )));
        }
    }
    Ok(())
}

pub fn validate_migrations(migrations: &Value) -> MigrateResult<()> {
    validate_migrations_structure(migrations)?;
    let steps = migrations_steps_array(migrations)?;
    let arr = steps.as_array().unwrap();
    for migration in arr {
        validate_custom_handlers(migration)?;
    }
    Ok(())
}

pub fn validate_migrations_with_warnings(migrations: &Value) -> MigrateResult<Vec<String>> {
    validate_migrations_structure(migrations)?;
    let steps = migrations_steps_array(migrations)?;
    let mut all = Vec::new();
    let arr = steps.as_array().unwrap();
    for migration in arr {
        all.extend(validate_migration(migration)?);
        validate_custom_handlers(migration)?;
    }
    Ok(all)
}
