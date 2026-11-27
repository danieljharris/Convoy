use thiserror::Error;

#[derive(Debug, Error, PartialEq)]
pub enum MigrateError {
    #[error("{message}")]
    Message {
        message: String,
        op: Option<String>,
        pointer: Option<String>,
    },
}

impl MigrateError {
    pub fn new(message: impl Into<String>) -> Self {
        Self::Message {
            message: message.into(),
            op: None,
            pointer: None,
        }
    }

    pub fn with_op(mut self, op: impl Into<String>) -> Self {
        let Self::Message { op: slot, .. } = &mut self;
        *slot = Some(op.into());
        self
    }

    pub fn with_pointer(mut self, pointer: impl Into<String>) -> Self {
        let Self::Message { pointer: slot, .. } = &mut self;
        *slot = Some(pointer.into());
        self
    }
}

pub type MigrateResult<T> = Result<T, MigrateError>;
