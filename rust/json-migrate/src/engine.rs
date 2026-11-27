use crate::apply::apply_migration_ops;
use crate::chain::{bump_document_version, plan_chain};
use crate::custom::{register_handler, CustomOpFn};
use crate::error::{MigrateError, MigrateResult};
use crate::validate::validate_migrations;
use serde_json::Value;

#[derive(Debug, Clone)]
pub struct MigrationDefinition {
    pub version_path: String,
}

impl Default for MigrationDefinition {
    fn default() -> Self {
        Self {
            version_path: "/version".to_string(),
        }
    }
}

pub struct MigrationEngine {
    definition: MigrationDefinition,
}

impl MigrationEngine {
    pub fn new() -> Self {
        Self {
            definition: MigrationDefinition::default(),
        }
    }

    pub fn with_version_path(version_path: impl Into<String>) -> Self {
        Self {
            definition: MigrationDefinition {
                version_path: version_path.into(),
            },
        }
    }

    pub fn register_handler(&self, name: impl Into<String>, handler: CustomOpFn) {
        register_handler(name, handler);
    }

    pub fn validate(&self, migrations: &Value) -> MigrateResult<()> {
        let _ = &self.definition;
        validate_migrations(migrations)
    }

    pub fn migrate(
        &self,
        input: Value,
        migrations: &Value,
        from_version: i64,
        to_version: i64,
    ) -> MigrateResult<Value> {
        if !(input.is_object() || input.is_array()) {
            return Err(MigrateError::new("document must be object or array"));
        }
        self.validate(migrations)?;
        let plan = plan_chain(migrations, from_version, to_version)?;
        let mut working = input;
        for migration in plan {
            apply_migration_ops(&mut working, &migration)?;
            let next = migration
                .get("toVersion")
                .and_then(Value::as_i64)
                .ok_or_else(|| MigrateError::new("migration missing toVersion"))?;
            bump_document_version(&mut working, &self.definition.version_path, next)?;
        }
        Ok(working)
    }

    pub fn migrate_atomic(
        &self,
        input: &Value,
        migrations: &Value,
        from_version: i64,
        to_version: i64,
    ) -> MigrateResult<Value> {
        self.migrate(input.clone(), migrations, from_version, to_version)
    }
}

impl Default for MigrationEngine {
    fn default() -> Self {
        Self::new()
    }
}

pub fn migrate_chain(
    input: Value,
    migrations: &Value,
    from_version: i64,
    to_version: i64,
) -> MigrateResult<Value> {
    MigrationEngine::new().migrate(input, migrations, from_version, to_version)
}

pub fn migrate_chain_atomic(
    input: &Value,
    migrations: &Value,
    from_version: i64,
    to_version: i64,
) -> MigrateResult<Value> {
    MigrationEngine::new().migrate_atomic(input, migrations, from_version, to_version)
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn engine_bumps_version_after_ops() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": [{"op": "set", "path": "/value", "value": 2}]
        }]);
        let input = json!({"version": 0, "value": 1});
        let engine = MigrationEngine::new();
        let out = engine.migrate_atomic(&input, &migrations, 0, 1).unwrap();
        assert_eq!(out, json!({"version": 1, "value": 2}));
    }

    #[test]
    fn validate_rejects_version_gap() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 2,
            "ops": []
        }]);
        let err = validate_migrations(&migrations).unwrap_err();
        assert!(err.to_string().contains("version gap"));
    }

    #[test]
    fn validate_rejects_missing_handler() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": [{"op": "custom", "handler": "nope", "args": {}}]
        }]);
        let err = validate_migrations(&migrations).unwrap_err();
        assert!(err.to_string().contains("missing handler"));
    }

    #[test]
    fn v0_to_v1_device_brief() {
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
                    "mapping": [{
                        "when": {"deviceMode": "basic", "authenticationMode": "cardOnly"},
                        "value": "card"
                    }],
                    "default": "none"
                },
                {"op": "remove", "path": "/config/deviceMode"},
                {"op": "remove", "path": "/config/authenticationMode"}
            ]
        }]);
        let input = json!({"version": 0, "config": {"deviceMode": "basic", "authenticationMode": "cardOnly"}});
        let engine = MigrationEngine::new();
        let out = engine.migrate_atomic(&input, &migrations, 0, 1).unwrap();
        assert_eq!(
            out,
            json!({"version": 1, "config": {"passthrough": "card"}})
        );
    }
}