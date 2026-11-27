use json_migrate::migrate_chain_atomic;
use json_migrate::{pointer, register_custom_op, MigrateResult};
use serde_json::Value;
use std::fs;
use walkdir::WalkDir;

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

fn register_conformance_custom_ops() {
    register_custom_op("conformance_inc", conformance_inc);
}

fn run_case(path: &std::path::Path) {
    let text = fs::read_to_string(path).unwrap();
    let test: Value = serde_json::from_str(&text).unwrap();
    let input = test.get("input").cloned().unwrap();
    let chain = test.get("chain").unwrap();
    let from_v = test.get("from_version").and_then(Value::as_i64).unwrap();
    let to_v = test.get("to_version").and_then(Value::as_i64).unwrap();
    let expect_error = test
        .get("expect_error")
        .and_then(Value::as_bool)
        .unwrap_or(false);
    let before = input.clone();
    let outcome = migrate_chain_atomic(&input, chain, from_v, to_v);
    if expect_error {
        assert!(outcome.is_err(), "expected error: {}", path.display());
        assert_eq!(input, before, "input mutated on failure");
        if let Some(expected) = test.get("expected") {
            assert_eq!(&input, expected);
        }
        return;
    }
    let got = outcome.unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    assert_eq!(
        got,
        test.get("expected").cloned().unwrap(),
        "{}",
        path.display()
    );
}

#[test]
fn conformance_cases() {
    register_conformance_custom_ops();
    let root = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../conformance/cases");
    let mut count = 0;
    for entry in WalkDir::new(root).into_iter().filter_map(Result::ok) {
        if entry.file_type().is_file() && entry.path().extension().is_some_and(|e| e == "json") {
            run_case(entry.path());
            count += 1;
        }
    }
    assert_eq!(count, 11, "expected 11 conformance cases");
}