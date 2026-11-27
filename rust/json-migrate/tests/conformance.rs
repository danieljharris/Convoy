use json_migrate::migrate_chain_atomic;
use serde_json::Value;
use std::fs;
use walkdir::WalkDir;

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
    let root = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../conformance/cases");
    let mut count = 0;
    for entry in WalkDir::new(root).into_iter().filter_map(Result::ok) {
        if entry.file_type().is_file() && entry.path().extension().is_some_and(|e| e == "json") {
            run_case(entry.path());
            count += 1;
        }
    }
    assert!(count >= 6, "expected conformance cases");
}
