use convoy::{merge_migration_steps, MigrateOptions, MigrateResult, MigrationEngine};
use serde_json::Value;
use std::fs;
use std::path::PathBuf;
use walkdir::WalkDir;

fn conformance_inc(doc: &mut Value, op: &Value) -> MigrateResult<()> {
    let path = op
        .get("args")
        .and_then(Value::as_object)
        .and_then(|a| a.get("path"))
        .and_then(Value::as_str)
        .ok_or_else(|| convoy::migrate_err("conformance_inc missing args.path"))?;
    let current = doc
        .pointer(path)
        .ok_or_else(|| convoy::migrate_err("conformance_inc: path not found"))?;
    let n = current
        .as_i64()
        .ok_or_else(|| convoy::migrate_err("conformance_inc: integer required"))?;
    if let Some(target) = doc.pointer_mut(path) {
        *target = Value::from(n + 1);
        Ok(())
    } else {
        Err(convoy::migrate_err("conformance_inc: path not found"))
    }
}

fn register_conformance_custom_ops(engine: &MigrationEngine) {
    engine.register_handler("conformance_inc", Box::new(conformance_inc));
}

fn load_catalog(test: &Value, repo_root: &std::path::Path) -> Value {
    if let Some(files) = test.get("migrationFiles").and_then(Value::as_array) {
        let steps: Vec<Value> = files
            .iter()
            .map(|rel| {
                let path = repo_root.join(rel.as_str().unwrap());
                let text = fs::read_to_string(&path).unwrap_or_else(|e| panic!("{path:?}: {e}"));
                serde_json::from_str(&text).unwrap_or_else(|e| panic!("{path:?}: {e}"))
            })
            .collect();
        merge_migration_steps(steps).unwrap_or_else(|e| panic!("merge migration files: {e}"))
    } else {
        test.get("migrations").cloned().unwrap()
    }
}

fn run_case(path: &std::path::Path, repo_root: &std::path::Path) {
    let text = fs::read_to_string(path).unwrap();
    let test: Value = serde_json::from_str(&text).unwrap();
    let engine = test
        .get("version_path")
        .and_then(Value::as_str)
        .map(MigrationEngine::with_version_path)
        .unwrap_or_default();
    register_conformance_custom_ops(&engine);
    let expect_error = test
        .get("expect_error")
        .and_then(Value::as_bool)
        .unwrap_or(false);
    let validate_only = test
        .get("validate_only")
        .and_then(Value::as_bool)
        .unwrap_or(false);

    let catalog = load_catalog(&test, repo_root);

    if validate_only {
        let outcome = engine.validate(&catalog);
        if expect_error {
            assert!(
                outcome.is_err(),
                "expected validation error: {}",
                path.display()
            );
        } else {
            outcome.unwrap_or_else(|e| panic!("{}: {e}", path.display()));
        }
        return;
    }

    let Some(input) = test.get("input").cloned() else {
        return;
    };

    let mut options = MigrateOptions::default();
    if let Some(to_v) = test.get("toVersion").and_then(Value::as_i64) {
        options.to_version = Some(to_v);
    }
    if let Some(to_s) = test.get("toVersionString").and_then(Value::as_str) {
        options.to_version_string = Some(to_s.to_string());
    }
    if let Some(from_v) = test.get("fromVersionOverride").and_then(Value::as_i64) {
        options.from_version = Some(from_v);
    }
    if let Some(from_s) = test
        .get("fromVersionStringOverride")
        .and_then(Value::as_str)
    {
        options.from_version_string = Some(from_s.to_string());
    }

    let before = input.clone();
    let outcome = engine.migrate_atomic(&input, &catalog, options);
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
    let repo_root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
    let root = repo_root.join("conformance/cases");
    let mut count = 0;
    for entry in WalkDir::new(root).into_iter().filter_map(Result::ok) {
        if entry.file_type().is_file() && entry.path().extension().is_some_and(|e| e == "json") {
            run_case(entry.path(), &repo_root);
            count += 1;
        }
    }
    assert_eq!(count, 26, "expected 26 conformance cases");
}
