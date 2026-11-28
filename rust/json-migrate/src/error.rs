/// Migration failures use plain `String` messages for parity with C++ `Result` (`StatusIssue` text).
/// Rust `std::result::Result` has no built-in Warn level; non-fatal cases such as `set_if_absent`
/// skips return `Ok(())`, while validation warnings are returned separately as `Vec<String>`.
pub type MigrateResult<T> = Result<T, String>;

#[inline]
pub fn migrate_err(message: impl Into<String>) -> String {
    message.into()
}
