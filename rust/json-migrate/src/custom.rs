use crate::error::MigrateResult;
use serde_json::Value;
use std::collections::HashMap;
use std::sync::{OnceLock, RwLock};

pub type CustomOpFn = fn(&mut Value, &Value) -> MigrateResult<()>;

static REGISTRY: OnceLock<RwLock<HashMap<String, CustomOpFn>>> = OnceLock::new();

pub fn custom_ops() -> &'static RwLock<HashMap<String, CustomOpFn>> {
    REGISTRY.get_or_init(|| RwLock::new(HashMap::new()))
}

pub fn register_custom_op(name: impl Into<String>, op: CustomOpFn) {
    custom_ops().write().unwrap().insert(name.into(), op);
}
