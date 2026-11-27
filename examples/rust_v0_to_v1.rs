use json_migrate::MigrationEngine;
use serde_json::json;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let migrations = json!([{
        "fromVersion": 0,
        "toVersion": 1,
        "description": "Replace deviceMode/authenticationMode with passthrough",
        "ops": [
            {
                "op": "derive_enum",
                "inputs": {
                    "deviceMode": "/config/deviceMode",
                    "authenticationMode": "/config/authenticationMode"
                },
                "output": "/config/passthrough",
                "mapping": [
                    {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"}
                ],
                "default": "none"
            },
            {"op": "remove", "path": "/config/deviceMode"},
            {"op": "remove", "path": "/config/authenticationMode"}
        ]
    }]);

    let input = json!({
        "version": 0,
        "config": {
            "deviceMode": "basic",
            "authenticationMode": "cardOnly"
        }
    });
    let snapshot = input.clone();
    let engine = MigrationEngine::new();
    let output = engine.migrate_atomic(&input, &migrations, 0, 1)?;
    println!("{}", serde_json::to_string_pretty(&output)?);
    assert_eq!(input, snapshot);
    Ok(())
}