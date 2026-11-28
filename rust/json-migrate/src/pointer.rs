use crate::error::{migrate_err, MigrateResult};
use serde_json::Value;

fn unescape(token: &str) -> String {
    let mut out = String::with_capacity(token.len());
    let bytes = token.as_bytes();
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'~' && i + 1 < bytes.len() {
            if bytes[i + 1] == b'0' {
                out.push('~');
                i += 2;
                continue;
            }
            if bytes[i + 1] == b'1' {
                out.push('/');
                i += 2;
                continue;
            }
        }
        out.push(bytes[i] as char);
        i += 1;
    }
    out
}

pub fn tokens(pointer: &str) -> MigrateResult<Vec<String>> {
    if pointer.is_empty() || pointer == "#" {
        return Ok(Vec::new());
    }
    if !pointer.starts_with('/') {
        return Err(migrate_err("pointer must start with '/'"));
    }
    Ok(pointer.split('/').skip(1).map(unescape).collect())
}

fn parse_index(token: &str) -> MigrateResult<usize> {
    token
        .parse::<usize>()
        .map_err(|_| migrate_err(format!("invalid array index: {token}")))
}

pub fn get_value<'a>(doc: &'a Value, pointer: &str) -> MigrateResult<&'a Value> {
    let mut cur = doc;
    for token in tokens(pointer)? {
        match cur {
            Value::Array(arr) => {
                let idx = parse_index(&token)?;
                cur = arr.get(idx).ok_or_else(|| {
                    migrate_err(format!("{} at {}", "array index out of range", pointer))
                })?;
            }
            Value::Object(map) => {
                cur = map
                    .get(&token)
                    .ok_or_else(|| migrate_err(format!("key not found: {token} at {pointer}")))?;
            }
            _ => {
                return Err(migrate_err(format!(
                    "{} at {}",
                    "cannot traverse scalar", pointer
                )))
            }
        }
    }
    Ok(cur)
}

pub fn set_at(doc: &mut Value, pointer: &str, value: Value) -> MigrateResult<()> {
    let toks = tokens(pointer)?;
    if toks.is_empty() {
        *doc = value;
        return Ok(());
    }
    let leaf = toks.last().unwrap().clone();
    let mut cur = doc;
    for token in &toks[..toks.len() - 1] {
        match cur {
            Value::Array(arr) => {
                let idx = parse_index(token)?;
                cur = arr.get_mut(idx).ok_or_else(|| {
                    migrate_err(format!("{} at {}", "array index out of range", pointer))
                })?;
            }
            Value::Object(map) => {
                cur = map
                    .get_mut(token)
                    .ok_or_else(|| migrate_err(format!("key not found: {token} at {pointer}")))?;
            }
            _ => {
                return Err(migrate_err(format!(
                    "{} at {}",
                    "cannot traverse scalar", pointer
                )))
            }
        }
    }
    match cur {
        Value::Array(arr) => {
            let idx = parse_index(&leaf)?;
            if idx >= arr.len() {
                return Err(migrate_err(format!(
                    "array index out of range (op=set) at {pointer}"
                )));
            }
            arr[idx] = value;
        }
        Value::Object(map) => {
            map.insert(leaf, value);
        }
        _ => {
            return Err(migrate_err(format!(
                "set parent must be object or array (op=set) at {pointer}"
            )))
        }
    }
    Ok(())
}

pub fn remove_at(doc: &mut Value, pointer: &str) -> MigrateResult<()> {
    let toks = tokens(pointer)?;
    if toks.is_empty() {
        return Err(migrate_err(format!(
            "cannot remove root (op=remove) at {pointer}"
        )));
    }
    let leaf = toks.last().unwrap().clone();
    let mut cur = doc;
    for token in &toks[..toks.len() - 1] {
        match cur {
            Value::Array(arr) => {
                let idx = parse_index(token)?;
                cur = arr.get_mut(idx).ok_or_else(|| {
                    migrate_err(format!("{} at {}", "array index out of range", pointer))
                })?;
            }
            Value::Object(map) => {
                cur = map
                    .get_mut(token)
                    .ok_or_else(|| migrate_err(format!("key not found: {token} at {pointer}")))?;
            }
            _ => {
                return Err(migrate_err(format!(
                    "{} at {}",
                    "cannot traverse scalar", pointer
                )))
            }
        }
    }
    match cur {
        Value::Array(arr) => {
            let idx = parse_index(&leaf)?;
            if idx >= arr.len() {
                return Err(migrate_err(format!(
                    "array index out of range (op=remove) at {pointer}"
                )));
            }
            arr.remove(idx);
        }
        Value::Object(map) => {
            if map.remove(&leaf).is_none() {
                return Err(migrate_err(format!(
                    "key not found (op=remove) at {pointer}"
                )));
            }
        }
        _ => {
            return Err(migrate_err(format!(
                "{} at {}",
                "remove parent must be object or array", pointer
            )))
        }
    }
    Ok(())
}
