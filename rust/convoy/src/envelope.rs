use serde::Deserialize;
use serde_json::Value;

pub enum Envelope {
    Ok {
        value: Option<Value>,
        warnings: Vec<String>,
    },
    Warn {
        value: Option<Value>,
        warnings: Vec<String>,
    },
    Error {
        message: String,
    },
}

#[derive(Deserialize)]
struct RawEnvelope {
    status: String,
    value: Option<Value>,
    message: Option<String>,
    warnings: Option<Vec<String>>,
}

pub fn parse_envelope(json: &str) -> crate::MigrateResult<Envelope> {
    let raw: RawEnvelope = serde_json::from_str(json)
        .map_err(|e| format!("invalid FFI envelope JSON: {e}"))?;
    let warnings = raw.warnings.unwrap_or_default();
    match raw.status.as_str() {
        "ok" => Ok(Envelope::Ok {
            value: raw.value,
            warnings,
        }),
        "warn" => Ok(Envelope::Warn {
            value: raw.value,
            warnings,
        }),
        "error" => Ok(Envelope::Error {
            message: raw
                .message
                .unwrap_or_else(|| "unknown error".to_string()),
        }),
        other => Err(format!("unknown envelope status: {other}")),
    }
}