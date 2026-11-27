use json_migrate::migrate_chain_atomic;
use serde_json::json;

fn main() {
    let chain = json!({
        "chain_id": "example",
        "migrations": [{
            "id": "example-0-to-1",
            "from_version": 0,
            "to_version": 1,
            "ops": [
                {"op": "rename", "from": "/user_name", "to": "/username"},
                {"op": "derive_enum", "path": "/status", "map": {"active": 1, "inactive": 0}},
                {"op": "set", "path": "/schema_version", "value": 1}
            ]
        }]
    });

    let input = json!({"schema_version": 0, "user_name": "ada", "status": "active"});
  let snapshot = input.clone();
    let output = migrate_chain_atomic(&input, &chain, 0, 1).expect("migrate");
    println!("{}", serde_json::to_string_pretty(&output).unwrap());
    assert_eq!(input, snapshot);
}