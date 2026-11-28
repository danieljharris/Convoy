use crate::apply::apply_migration_ops;
use crate::catalog::{chain_latest_version, migrations_steps_array, read_document_version};
use crate::chain::{bump_document_version, plan_chain};
use crate::custom::{register_handler, CustomOpFn};
use crate::error::{migrate_err, MigrateResult};
use crate::validate::validate_migrations;
use serde_json::Value;

#[derive(Debug, Clone)]
pub struct MigrationDefinition {
    pub version_path: String,
}

#[derive(Debug, Clone, Default)]
pub struct MigrateOptions {
    pub from_version: Option<i64>,
    pub to_version: Option<i64>,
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
        catalog: &Value,
        options: MigrateOptions,
    ) -> MigrateResult<Value> {
        if !(input.is_object() || input.is_array()) {
            return Err(migrate_err("document must be object or array"));
        }
        let steps = migrations_steps_array(catalog)?;
        let migrations = steps
            .as_array()
            .ok_or_else(|| migrate_err("migrations must be array"))?;
        self.validate(catalog)?;

        let from_version = match options.from_version {
            Some(v) => v,
            None => read_document_version(&input, &self.definition.version_path)?,
        };

        let to_version = match options.to_version {
            Some(v) => v,
            None => chain_latest_version(&steps)?,
        };

        let plan = plan_chain(&Value::Array(migrations.clone()), from_version, to_version)?;
        let mut working = input;
        for migration in plan {
            apply_migration_ops(&mut working, &migration)?;
            let next = migration
                .get("toVersion")
                .and_then(Value::as_i64)
                .ok_or_else(|| migrate_err("migration missing toVersion"))?;
            bump_document_version(&mut working, &self.definition.version_path, next)?;
        }
        Ok(working)
    }

    pub fn migrate_atomic(
        &self,
        input: &Value,
        catalog: &Value,
        options: MigrateOptions,
    ) -> MigrateResult<Value> {
        self.migrate(input.clone(), catalog, options)
    }
}

impl Default for MigrationEngine {
    fn default() -> Self {
        Self::new()
    }
}

pub fn migrate_chain(
    input: Value,
    catalog: &Value,
    options: MigrateOptions,
) -> MigrateResult<Value> {
    MigrationEngine::new().migrate(input, catalog, options)
}

pub fn migrate_chain_atomic(
    input: &Value,
    catalog: &Value,
    options: MigrateOptions,
) -> MigrateResult<Value> {
    MigrationEngine::new().migrate_atomic(input, catalog, options)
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
        let out = engine
            .migrate_atomic(&input, &migrations, MigrateOptions::default())
            .unwrap();
        assert_eq!(out, json!({"version": 1, "value": 2}));
    }

    #[test]
    fn missing_version_treated_as_zero() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": [{"op": "set", "path": "/value", "value": 2}]
        }]);
        let input = json!({"value": 1});
        let engine = MigrationEngine::new();
        let out = engine
            .migrate_atomic(&input, &migrations, MigrateOptions::default())
            .unwrap();
        assert_eq!(out, json!({"version": 1, "value": 2}));
    }

    #[test]
    fn non_integer_version_errors() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": []
        }]);
        let input = json!({"version": "nope"});
        let engine = MigrationEngine::new();
        let err = engine
            .migrate_atomic(&input, &migrations, MigrateOptions::default())
            .unwrap_err();
        assert!(err.to_string().contains("integer"));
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
    fn already_at_latest_is_noop() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": [{"op": "set", "path": "/value", "value": 2}]
        }]);
        let input = json!({"version": 1, "value": 2});
        let engine = MigrationEngine::new();
        let out = engine
            .migrate_atomic(&input, &migrations, MigrateOptions::default())
            .unwrap();
        assert_eq!(out, input);
    }

    #[test]
    fn task_partial_v0_to_v2() {
        let migrations = json!([{
            "fromVersion": 0,
            "toVersion": 1,
            "ops": [{"op": "set", "path": "/value", "value": 1}]
        }, {
            "fromVersion": 1,
            "toVersion": 2,
            "ops": [{"op": "set", "path": "/value", "value": 2}]
        }]);
        let input = json!({"version": 1, "value": 1});
        let engine = MigrationEngine::new();
        let out = engine
            .migrate_atomic(
                &input,
                &migrations,
                MigrateOptions {
                    from_version: None,
                    to_version: Some(2),
                },
            )
            .unwrap();
        assert_eq!(out, json!({"version": 2, "value": 2}));
    }
}
