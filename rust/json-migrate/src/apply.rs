use crate::custom::custom_ops;
use crate::error::{MigrateError, MigrateResult};
use crate::pointer;
use serde_json::Value;
pub fn apply_op(doc: &mut Value, op: &Value) -> MigrateResult<()> {
    let kind = op
        .get("op")
        .and_then(Value::as_str)
        .ok_or_else(|| MigrateError::new("op object must contain 'op'"))?;

    match kind {
        "set" => {
            let path = op
                .get("path")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("set missing path"))?;
            let value = op
                .get("value")
                .cloned()
                .ok_or_else(|| MigrateError::new("set missing value"))?;
            pointer::set_at(doc, path, value)
        }
        "remove" => {
            let path = op
                .get("path")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("remove missing path"))?;
            pointer::remove_at(doc, path)
        }
        "copy" | "move" => {
            let from = op
                .get("from")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("copy/move missing from"))?;
            let to = op
                .get("to")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("copy/move missing to"))?;
            let copied = pointer::get_value(doc, from)?.clone();
            pointer::set_at(doc, to, copied)?;
            if kind == "move" {
                pointer::remove_at(doc, from)?;
            }
            Ok(())
        }
        "rename" => {
            let from = op
                .get("from")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("rename missing from"))?;
            let to = op
                .get("to")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("rename missing to"))?;
            let value = pointer::get_value(doc, from)?.clone();
            pointer::set_at(doc, to, value)?;
            pointer::remove_at(doc, from)
        }
        "set_if_absent" => {
            let path = op
                .get("path")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("set_if_absent missing path"))?;
            if pointer::get_value(doc, path).is_ok() {
                return Ok(());
            }
            let value = op
                .get("value")
                .cloned()
                .ok_or_else(|| MigrateError::new("set_if_absent missing value"))?;
            pointer::set_at(doc, path, value)
        }
        "derive_enum" => {
            let path = op
                .get("path")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("derive_enum missing path"))?;
            let map = op
                .get("map")
                .ok_or_else(|| MigrateError::new("derive_enum missing map"))?;
            let Value::Object(mapping) = map else {
                return Err(MigrateError::new("derive_enum.map must be object")
                    .with_op(kind)
                    .with_pointer(path));
            };
            let current = pointer::get_value(doc, path)?;
            let key = match current {
                Value::String(s) => s.clone(),
                other => other.to_string(),
            };
            let mapped = mapping.get(&key).cloned().ok_or_else(|| {
                MigrateError::new(format!("derive_enum: unmapped value '{key}'"))
                    .with_op(kind)
                    .with_pointer(path)
            })?;
            pointer::set_at(doc, path, mapped)
        }
        "custom" => {
            let name = op
                .get("name")
                .and_then(Value::as_str)
                .ok_or_else(|| MigrateError::new("custom missing name"))?;
            custom_ops().read().unwrap().get(name).ok_or_else(|| {
                MigrateError::new(format!("unknown custom op: {name}")).with_op(kind)
            })?(doc, op)
        }
        _ => Err(MigrateError::new(format!("unknown op: {kind}")).with_op(kind)),
    }
}

pub fn apply_migration_doc(mut doc: Value, migration: &Value) -> MigrateResult<Value> {
    let ops = migration
        .get("ops")
        .and_then(Value::as_array)
        .ok_or_else(|| MigrateError::new("migration.ops must be array"))?;
    for op in ops {
        apply_op(&mut doc, op)?;
    }
    Ok(doc)
}
