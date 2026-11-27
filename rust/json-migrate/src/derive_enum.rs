use crate::error::{MigrateError, MigrateResult};
use crate::pointer;
use serde_json::{Map, Value};

#[derive(Clone)]
struct MappingEntry {
    when: Value,
    value: Value,
}

fn parse_mapping(op: &Value) -> MigrateResult<Vec<MappingEntry>> {
    let mapping = op
        .get("mapping")
        .and_then(Value::as_array)
        .ok_or_else(|| MigrateError::new("derive_enum.mapping must be an array"))?;
    let mut entries = Vec::with_capacity(mapping.len());
    for item in mapping {
        let when = item
            .get("when")
            .and_then(Value::as_object)
            .cloned()
            .map(Value::Object)
            .ok_or_else(|| MigrateError::new("derive_enum mapping when must be an object"))?;
        let value = item
            .get("value")
            .cloned()
            .ok_or_else(|| MigrateError::new("derive_enum mapping entry must contain when and value"))?;
        entries.push(MappingEntry { when, value });
    }
    if entries.is_empty() {
        return Err(MigrateError::new("derive_enum.mapping must not be empty"));
    }
    Ok(entries)
}

fn when_shadows(earlier: &Map<String, Value>, later: &Map<String, Value>) -> bool {
    earlier
        .iter()
        .all(|(k, v)| later.get(k).is_some_and(|lv| lv == v))
}

fn when_matches(when: &Map<String, Value>, inputs: &Map<String, Value>) -> bool {
    when.iter()
        .all(|(k, v)| inputs.get(k).is_some_and(|iv| iv == v))
}

pub fn validate_derive_enum_op(op: &Value, collect_warnings: bool) -> MigrateResult<Vec<String>> {
    let inputs = op
        .get("inputs")
        .and_then(Value::as_object)
        .ok_or_else(|| MigrateError::new("derive_enum missing inputs object"))?;
    if op.get("output").and_then(Value::as_str).is_none() {
        return Err(MigrateError::new("derive_enum missing output pointer"));
    }
    let entries = parse_mapping(op)?;
    let mut prior_when: Vec<(Value, usize)> = Vec::new();
    for (index, entry) in entries.iter().enumerate() {
        let Value::Object(ref when) = entry.when else {
            return Err(MigrateError::new("derive_enum mapping when must be an object"));
        };
        for key in when.keys() {
            if !inputs.contains_key(key) {
                return Err(MigrateError::new(format!(
                    "derive_enum when key '{key}' is not in inputs"
                )));
            }
        }
        if let Some((_, prev)) = prior_when.iter().find(|(w, _)| w == &entry.when) {
            return Err(MigrateError::new(format!(
                "derive_enum duplicate when clause (indices {prev} and {index})"
            )));
        }
        prior_when.push((entry.when.clone(), index));
    }
    let mut warnings = Vec::new();
    if collect_warnings {
        for i in 0..entries.len() {
            let Value::Object(ref earlier) = entries[i].when else {
                continue;
            };
            for (j, entry) in entries.iter().enumerate().skip(i + 1) {
                let Value::Object(ref later) = entry.when else {
                    continue;
                };
                if when_shadows(earlier, later) {
                    warnings.push(format!(
                        "derive_enum: mapping entry {j} is shadowed by entry {i}"
                    ));
                }
            }
        }
    }
    Ok(warnings)
}

pub fn apply_derive_enum(doc: &mut Value, op: &Value) -> MigrateResult<()> {
    let output = op
        .get("output")
        .and_then(Value::as_str)
        .ok_or_else(|| MigrateError::new("derive_enum missing output pointer"))?;
    validate_derive_enum_op(op, false)?;
    let inputs_spec = op
        .get("inputs")
        .and_then(Value::as_object)
        .ok_or_else(|| MigrateError::new("derive_enum missing inputs object"))?;
    let mut input_values = Map::new();
    for (name, ptr) in inputs_spec {
        let path = ptr
            .as_str()
            .ok_or_else(|| MigrateError::new("derive_enum input pointer must be a string"))?;
        let val = pointer::get_value(doc, path)?;
        input_values.insert(name.clone(), val.clone());
    }
    let entries = parse_mapping(op)?;
    for entry in &entries {
        let Value::Object(ref when) = entry.when else {
            continue;
        };
        if when_matches(when, &input_values) {
            return pointer::set_at(doc, output, entry.value.clone());
        }
    }
    if let Some(default) = op.get("default") {
        return pointer::set_at(doc, output, default.clone());
    }
    Err(MigrateError::new("derive_enum: no matching rule and no default")
        .with_op("derive_enum")
        .with_pointer(output))
}