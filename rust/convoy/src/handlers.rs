use serde_json::Value;
use std::collections::HashMap;
use std::sync::{Mutex, OnceLock};

pub type CustomOpFn = Box<dyn FnMut(&mut Value, &Value) -> crate::MigrateResult<()> + Send>;

fn registry() -> &'static Mutex<HashMap<String, CustomOpFn>> {
    static REG: OnceLock<Mutex<HashMap<String, CustomOpFn>>> = OnceLock::new();
    REG.get_or_init(|| Mutex::new(HashMap::new()))
}

pub fn install_handler(name: String, handler: CustomOpFn) {
    registry()
        .lock()
        .expect("handler registry poisoned")
        .insert(name, handler);
}

/// Returns `Ok(warning_messages)` on success (warnings from the handler itself are not used here;
/// C++ `Warn` on custom ops is surfaced via status).
pub fn dispatch(name: &str, doc: &mut Value, op: &Value) -> crate::MigrateResult<Vec<String>> {
    let mut guard = registry()
        .lock()
        .expect("handler registry poisoned");
    let handler = guard
        .get_mut(name)
        .ok_or_else(|| format!("missing Rust handler: {name}"))?;
    handler(doc, op).map(|_| Vec::new())
}