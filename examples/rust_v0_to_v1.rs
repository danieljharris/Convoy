use json_migrate::migrate_chain_atomic;
use serde_json::json;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let chain = json!({
        "chain_id": "device",
        "migrations": [{
            "id": "device-0-to-1",
            "from_version": 0,
            "to_version": 1,
            "ops": [
                {
                    "op": "derive_enum",
                    "inputs": {
                        "deviceMode": "/deviceMode",
                        "authenticationMode": "/authenticationMode"
                    },
                    "output": "/authMethod",
                    "mapping": [
                        {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"},
                        {"when": {"deviceMode": "basic"}, "value": "passthrough"}
                    ],
                    "default": "unknown"
                },
                {"op": "set", "path": "/schema_version", "value": 1}
            ]
        }]
    });

    let input = json!({
        "schema_version": 0,
        "deviceMode": "basic",
        "authenticationMode": "cardOnly"
    });
    let snapshot = input.clone();
    let output = migrate_chain_atomic(&input, &chain, 0, 1)?;
    println!("{}", serde_json::to_string_pretty(&output)?);
    assert_eq!(input, snapshot);
    Ok(())
}