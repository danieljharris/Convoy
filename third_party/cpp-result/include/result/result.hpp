#pragma once

#include <expected>
#include <format>
#include <functional>
#include <optional>
#include <ostream>
#include <source_location>
#include <string>
#include <string_view>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

#include <atomic>

namespace result {

/// Tag type: default `Result<T>` uses tri-state Ok / Warn / Error semantics instead of a plain `E`.
struct StatusSeverity {};

/// Severity level for the default `Result<T>` (single-template-argument form).
enum class StatusLevel { Ok, Warn, Error };

[[nodiscard]] constexpr const char* to_string(StatusLevel level) noexcept {
  switch (level) {
    case StatusLevel::Ok:
      return "Ok";
    case StatusLevel::Warn:
      return "Warn";
    case StatusLevel::Error:
      return "Error";
  }
  return "Error";
}

inline std::ostream& operator<<(std::ostream& os, StatusLevel level) {
  return os << to_string(level);
}

/// Message attached to Warn or Error on the default status `Result`.
struct StatusIssue {
  StatusLevel level = StatusLevel::Error;
  std::string message;

  StatusIssue() = default;

  StatusIssue(StatusLevel lvl, std::string msg) : level(lvl), message(std::move(msg)) {}

  explicit StatusIssue(std::string msg)
      : level(StatusLevel::Error), message(std::move(msg)) {}

  [[nodiscard]] bool operator==(const StatusIssue& other) const = default;
};

inline std::ostream& operator<<(std::ostream& os, const StatusIssue& issue) {
  os << issue.level;
  if (!issue.message.empty()) {
    os << ": " << issue.message;
  }
  return os;
}

namespace log {

using StatusHandler = void (*)(StatusLevel level, const StatusIssue& issue, std::source_location where);

/// Optional hook when an error is propagated through `TRY` (debug by default; not error-level).
using TryPropagationHandler = void (*)(const StatusIssue& issue, std::source_location try_site);

inline std::atomic<StatusHandler>& status_handler_slot() {
  static std::atomic<StatusHandler> slot{nullptr};
  return slot;
}

inline std::atomic<TryPropagationHandler>& try_propagation_handler_slot() {
  static std::atomic<TryPropagationHandler> slot{nullptr};
  return slot;
}

inline std::atomic<bool>& try_propagation_logging_enabled_slot() {
  static std::atomic<bool> enabled{true};
  return enabled;
}

inline void set_status_handler(StatusHandler handler) noexcept {
  status_handler_slot().store(handler, std::memory_order_release);
}

inline void clear_status_handler() noexcept {
  status_handler_slot().store(nullptr, std::memory_order_release);
}

[[nodiscard]] inline StatusHandler status_handler() noexcept {
  return status_handler_slot().load(std::memory_order_acquire);
}

inline void set_try_propagation_handler(TryPropagationHandler handler) noexcept {
  try_propagation_handler_slot().store(handler, std::memory_order_release);
}

inline void clear_try_propagation_handler() noexcept {
  try_propagation_handler_slot().store(nullptr, std::memory_order_release);
}

inline void set_try_propagation_logging(bool enabled) noexcept {
  try_propagation_logging_enabled_slot().store(enabled, std::memory_order_release);
}

[[nodiscard]] inline bool try_propagation_logging_enabled() noexcept {
  return try_propagation_logging_enabled_slot().load(std::memory_order_acquire);
}

namespace detail {

inline void emit_status(StatusLevel level, const StatusIssue& issue,
                        std::source_location where) noexcept {
  if (StatusHandler fn = status_handler()) {
    fn(level, issue, where);
  }
}

inline void emit_try_propagation(const StatusIssue& issue,
                                 std::source_location try_site) noexcept {
  if (!try_propagation_logging_enabled()) {
    return;
  }
  if (TryPropagationHandler fn = try_propagation_handler_slot().load(std::memory_order_acquire)) {
    fn(issue, try_site);
    return;
  }
  if (StatusHandler fn = status_handler()) {
      StatusIssue trace(StatusLevel::Ok, std::string("TRY propagated: ") + issue.message);
    fn(StatusLevel::Ok, trace, try_site);
  }
}

}  // namespace detail
}  // namespace log

/// Specialize to `std::true_type` when successful values in `Result<T, E>` expose
/// `bool is_result_warning() const` on `T`. Otherwise `Result<T, E>::isWarn()` is always false.
template <typename E, typename = void>
struct error_type_warn_opt_in : std::false_type {};

template <typename E>
inline constexpr bool error_type_warn_opt_in_v = error_type_warn_opt_in<E>::value;

/// Convert an error payload when changing `Result<…, E1>` to `Result<…, E2>`.
/// Specialize when `E2` is not constructible from `E1` (e.g. `StatusIssue` ↔ custom `E`).
template <typename ToE, typename FromE, typename = void>
struct error_convert {
  template <typename F>
    requires std::constructible_from<ToE, F>
  static ToE convert(F&& from) {
    return ToE(std::forward<F>(from));
  }
};

template <typename E>
struct error_convert<E, E> {
  static E convert(E value) { return value; }
};

template <typename T, typename E = StatusSeverity>
class Result;

namespace detail {

template <typename E>
struct is_status_severity : std::is_same<E, StatusSeverity> {};

template <typename E>
inline constexpr bool is_status_severity_v = is_status_severity<E>::value;
[[noreturn]] inline void throw_bad_access(const StatusIssue& issue) {
  throw std::bad_expected_access<StatusIssue>(issue);
}

template <typename R>
inline constexpr bool try_should_propagate(const R& r) {
  return r.isError();
}

template <typename R>
auto try_unwrap_value(R&& r) {
  using Raw = std::remove_cvref_t<R>;
  if constexpr (std::is_void_v<typename Raw::value_type>) {
    return 0;
  } else {
    return std::forward<R>(r).value();
  }
}

template <typename V>
[[nodiscard]] inline bool value_indicates_warning(const V& value) {
  if constexpr (requires { { value.is_result_warning() } -> std::convertible_to<bool>; }) {
    return value.is_result_warning();
  } else {
    return false;
  }
}

template <typename ToT, typename FromT, typename From>
[[nodiscard]] ToT convert_ok_value(From&& from) {
  if constexpr (std::is_void_v<ToT>) {
    return;
  } else if constexpr (std::is_void_v<FromT>) {
    (void)from;
    return ToT{};
  } else {
    return ToT(std::forward<From>(from));
  }
}

template <typename ToT>
[[nodiscard]] ToT default_ok_value() {
  if constexpr (std::is_void_v<ToT>) {
    return;
  } else {
    return ToT{};
  }
}

template <typename ToE, typename FromE, typename From>
[[nodiscard]] ToE convert_error_payload(From&& from) {
  if constexpr (std::is_same_v<std::remove_cvref_t<ToE>, std::remove_cvref_t<FromE>>) {
    return std::forward<From>(from);
  } else {
    return error_convert<ToE, std::remove_cvref_t<FromE>>::convert(std::forward<From>(from));
  }
}

template <typename Dest, typename Source>
[[nodiscard]] Dest convert_result_error(Source&& source) {
  using S = std::remove_cvref_t<Source>;
  using D = Dest;
  using FromE = typename S::error_type;
  using ToE = typename D::error_type;

  if constexpr (S::uses_builtin_status && D::uses_builtin_status) {
    return D::MakeError(source.error());
  } else if constexpr (S::uses_builtin_status && !D::uses_builtin_status) {
    return D(std::unexpected<ToE>(convert_error_payload<ToE, StatusIssue>(source.error())));
  } else if constexpr (!S::uses_builtin_status && D::uses_builtin_status) {
    return D::MakeError(convert_error_payload<StatusIssue, FromE>(source.error()));
  } else {
    return D(std::unexpected<ToE>(convert_error_payload<ToE, FromE>(source.error())));
  }
}

template <typename Dest, typename Source>
[[nodiscard]] Dest convert_result(Source&& source) {
  using S = std::remove_cvref_t<Source>;
  using D = Dest;
  using FromT = typename S::value_type;
  using ToT = typename D::value_type;

  if (source.isError()) {
    return convert_result_error<Dest>(std::forward<Source>(source));
  }

  if (source.isWarn()) {
    if constexpr (S::uses_builtin_status && D::uses_builtin_status) {
      const StatusIssue& w = source.warning();
      if constexpr (std::is_void_v<ToT>) {
        return D::MakeWarn(w.message);
      } else if constexpr (std::is_void_v<FromT>) {
        return D::MakeWarn(default_ok_value<ToT>(), w.message);
      } else if constexpr (std::is_constructible_v<ToT, FromT>) {
        return D::MakeWarn(convert_ok_value<ToT, FromT>(std::forward<Source>(source).value()), w.message);
      } else {
        static_assert(sizeof(ToT) == 0, "Incompatible Result value types for Warn conversion");
      }
    } else {
      // Custom `E` results do not carry default-status Warn metadata; keep the success value only.
      if constexpr (std::is_void_v<FromT>) {
        return D{};
      } else if constexpr (std::is_void_v<ToT>) {
        return D{};
      } else if constexpr (std::is_constructible_v<ToT, FromT>) {
        return D(convert_ok_value<ToT, FromT>(std::forward<Source>(source).value()));
      } else {
        static_assert(sizeof(ToT) == 0, "Incompatible Result value types for Warn conversion");
      }
    }
  }

  if constexpr (std::is_void_v<FromT> && std::is_void_v<ToT>) {
    return D{};
  } else if constexpr (std::is_void_v<FromT>) {
    return D(default_ok_value<ToT>());
  } else if constexpr (std::is_void_v<ToT>) {
    return D{};
  } else if constexpr (std::is_constructible_v<ToT, FromT>) {
    return D(convert_ok_value<ToT, FromT>(std::forward<Source>(source).value()));
  } else {
    static_assert(sizeof(ToT) == 0, "Incompatible Result value types for Ok conversion");
  }
}

template <typename R>
struct propagation_payload {
  std::remove_cvref_t<R> inner;

  template <typename Dest>
  operator Dest() && {
    return convert_result_error<Dest>(std::move(inner));
  }
};

template <typename U>
struct is_propagation_payload : std::false_type {};

template <typename R>
struct is_propagation_payload<propagation_payload<R>> : std::true_type {};

template <typename U>
inline constexpr bool is_propagation_payload_v = is_propagation_payload<std::remove_cvref_t<U>>::value;

}  // namespace detail

/// Error payload for returning `return Error("...");` from default `Result<T>` functions.
class StatusUnexpected {
 public:
  StatusUnexpected(std::string message)
      : issue_(StatusLevel::Error, std::move(message)) {}

  StatusUnexpected(const char* message)
      : issue_(StatusLevel::Error, message ? message : "") {}

  StatusUnexpected(const StatusUnexpected&) = delete;
  StatusUnexpected& operator=(const StatusUnexpected&) = delete;
  StatusUnexpected(StatusUnexpected&&) = default;
  StatusUnexpected& operator=(StatusUnexpected&&) = default;

  [[nodiscard]] const StatusIssue& issue() const noexcept { return issue_; }

  template <typename T>
  operator Result<T, StatusSeverity>() const {
    return Result<T, StatusSeverity>::MakeError(issue_);
  }

 private:
  StatusIssue issue_;
};

/// Custom error payload for `return Error(my_err);` — converts to `Result<T, E>` (and across `error_convert`).
template <typename E>class TypedUnexpected {
 public:
  TypedUnexpected(E error, std::source_location where = std::source_location::current())
      : error_(std::move(error)), where_(where) {}

  TypedUnexpected(const TypedUnexpected&) = delete;
  TypedUnexpected& operator=(const TypedUnexpected&) = delete;
  TypedUnexpected(TypedUnexpected&&) = default;
  TypedUnexpected& operator=(TypedUnexpected&&) = default;

  [[nodiscard]] const E& error() const noexcept { return error_; }
  [[nodiscard]] E& error() noexcept { return error_; }
  [[nodiscard]] std::source_location where() const noexcept { return where_; }

  [[nodiscard]] E release_error() && { return std::move(error_); }

  template <typename T>
  [[nodiscard]] operator Result<T, E>() const& {
    return Result<T, E>(std::unexpected<E>(error_));
  }

  template <typename T>
  [[nodiscard]] operator Result<T, E>() && {
    return Result<T, E>(std::unexpected<E>(std::move(error_)));
  }

  template <typename T, typename ToE>
    requires(!std::is_same_v<ToE, E> && detail::is_status_severity_v<ToE>)
  [[nodiscard]] operator Result<T, ToE>() const& {
    return Result<T, ToE>::MakeError(
        detail::convert_error_payload<StatusIssue, E>(error_));
  }

  template <typename T, typename ToE>
    requires(!std::is_same_v<ToE, E> && detail::is_status_severity_v<ToE>)
  [[nodiscard]] operator Result<T, ToE>() && {
    return Result<T, ToE>::MakeError(
        detail::convert_error_payload<StatusIssue, E>(std::move(error_)));
  }

  template <typename T, typename ToE>
    requires(!std::is_same_v<ToE, E> && !detail::is_status_severity_v<ToE>)
  [[nodiscard]] operator Result<T, ToE>() const& {
    return Result<T, ToE>(
        std::unexpected<ToE>(detail::convert_error_payload<ToE, E>(error_)));
  }

  template <typename T, typename ToE>
    requires(!std::is_same_v<ToE, E> && !detail::is_status_severity_v<ToE>)
  [[nodiscard]] operator Result<T, ToE>() && {
    return Result<T, ToE>(
        std::unexpected<ToE>(detail::convert_error_payload<ToE, E>(std::move(error_))));
  }

 private:
  E error_;
  std::source_location where_;
};

namespace detail {

template <typename R>
[[nodiscard]] auto try_propagate(R&& r, std::source_location try_site) {
  using Raw = std::remove_cvref_t<R>;
  if constexpr (Raw::uses_builtin_status) {
    if (r.isError()) {
      log::detail::emit_try_propagation(r.error(), try_site);
    }
  }
  return propagation_payload<R>{std::forward<R>(r)};
}

}  // namespace detail

// --- Default tri-state Result<T> ---

template <typename T>
class Result<T, StatusSeverity> {
 public:
  static constexpr bool uses_builtin_status = true;
  using value_type = T;
  using error_type = StatusIssue;

  template <typename U>
    requires(std::constructible_from<T, U> &&
             !detail::is_propagation_payload_v<std::remove_cvref_t<U>>)
  Result(U&& value) : level_(StatusLevel::Ok), value_(std::forward<U>(value)) {}

  Result(StatusUnexpected err) : level_(StatusLevel::Error), issue_(err.issue()) {}

  template <typename U>
    requires(!std::is_same_v<U, T>)
  Result(Result<U, StatusSeverity>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  template <typename U, typename Err>
    requires(!detail::is_status_severity_v<Err>)
  Result(Result<U, Err>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  Result(const Result&) = default;
  Result(Result&&) = default;
  Result& operator=(const Result&) = default;
  Result& operator=(Result&&) = default;

  static Result MakeOk(T value) { return Result(std::move(value)); }

  static Result MakeWarn(T value, std::string message) {
    Result r(std::move(value));
    r.level_ = StatusLevel::Warn;
    r.issue_ = StatusIssue(StatusLevel::Warn, std::move(message));
    return r;
  }

  static Result MakeWarnLogged(T value, std::string message, std::source_location where) {
    Result r = MakeWarn(std::move(value), std::move(message));
    log::detail::emit_status(StatusLevel::Warn, r.issue_, where);
    return r;
  }

  static Result MakeError(StatusIssue issue) {
    Result r;
    r.level_ = StatusLevel::Error;
    if (issue.level != StatusLevel::Error) {
      issue.level = StatusLevel::Error;
    }
    r.issue_ = std::move(issue);
    return r;
  }

  static Result MakeError(std::string message) {
    return MakeError(StatusIssue(StatusLevel::Error, std::move(message)));
  }

  [[nodiscard]] StatusLevel level() const noexcept { return level_; }
  [[nodiscard]] bool isOk() const noexcept { return level_ == StatusLevel::Ok; }
  [[nodiscard]] bool isWarn() const noexcept { return level_ == StatusLevel::Warn; }
  [[nodiscard]] bool isError() const noexcept { return level_ == StatusLevel::Error; }
  [[nodiscard]] bool is_ok() const noexcept { return isOk(); }
  [[nodiscard]] bool is_warn() const noexcept { return isWarn(); }
  [[nodiscard]] bool is_err() const noexcept { return isError(); }
  [[nodiscard]] bool has_value() const noexcept { return !isError(); }
  explicit operator bool() const noexcept { return has_value(); }

  [[nodiscard]] T& value() & {
    if (isError()) {
      detail::throw_bad_access(issue_);
    }
    return *value_;
  }

  [[nodiscard]] const T& value() const& {
    if (isError()) {
      detail::throw_bad_access(issue_);
    }
    return *value_;
  }

  [[nodiscard]] T&& value() && {
    if (isError()) {
      detail::throw_bad_access(issue_);
    }
    return std::move(*value_);
  }

  [[nodiscard]] T& unwrap() & { return value(); }
  [[nodiscard]] const T& unwrap() const& { return value(); }
  [[nodiscard]] T&& unwrap() && { return std::move(*this).value(); }

  [[nodiscard]] const StatusIssue& error() const {
    if (!isError()) {
      detail::throw_bad_access(issue_);
    }
    return issue_;
  }
  [[nodiscard]] const StatusIssue& warning() const {
    if (!isWarn()) {
      detail::throw_bad_access(issue_);
    }
    return issue_;
  }

  [[nodiscard]] T value_or(T default_value) const& {
    return has_value() ? *value_ : std::move(default_value);
  }

  [[nodiscard]] T value_or(T default_value) && {
    return has_value() ? std::move(*value_) : std::move(default_value);
  }

  [[nodiscard]] T unwrap_or(T default_value) const& { return value_or(std::move(default_value)); }
  [[nodiscard]] T unwrap_or(T default_value) && { return std::move(*this).value_or(std::move(default_value)); }

  template <typename U>
    requires(!std::is_same_v<U, T>)
  [[nodiscard]] Result<U, StatusSeverity> cast() && {
    return detail::convert_result<Result<U, StatusSeverity>>(std::move(*this));
  }

  template <typename F>
  auto map(F&& f) const& -> Result<std::invoke_result_t<F, const T&>, StatusSeverity> {
    using U = std::invoke_result_t<F, const T&>;
    if (isError()) {
      return Result<U, StatusSeverity>::MakeError(issue_);
    }
    if (isWarn()) {
      return Result<U, StatusSeverity>::MakeWarn(std::invoke(std::forward<F>(f), *value_), issue_.message);
    }
    return Result<U, StatusSeverity>(std::invoke(std::forward<F>(f), *value_));
  }

  template <typename F>
  auto map(F&& f) && -> Result<std::invoke_result_t<F, T&&>, StatusSeverity> {
    using U = std::invoke_result_t<F, T&&>;
    if (isError()) {
      return Result<U, StatusSeverity>::MakeError(std::move(issue_));
    }
    if (isWarn()) {
      return Result<U, StatusSeverity>::MakeWarn(std::invoke(std::forward<F>(f), std::move(*value_)),
                                                  std::move(issue_.message));
    }
    return Result<U, StatusSeverity>(std::invoke(std::forward<F>(f), std::move(*value_)));
  }

  template <typename F>
  auto map_err(F&& f) const& -> Result<T, StatusSeverity> {
    if (!isError()) {
      return *this;
    }
    return MakeError(std::invoke(std::forward<F>(f), issue_));
  }

  template <typename F>
  auto map_err(F&& f) && -> Result<T, StatusSeverity> {
    if (!isError()) {
      return std::move(*this);
    }
    return MakeError(std::invoke(std::forward<F>(f), std::move(issue_)));
  }

  template <typename F>
  auto and_then(F&& f) const& -> std::invoke_result_t<F, const T&> {
    if (isError()) {
      using Ret = std::invoke_result_t<F, const T&>;
      return Ret(StatusUnexpected(issue_.message));
    }
    return std::invoke(std::forward<F>(f), *value_);
  }
  template <typename F>
  auto and_then(F&& f) && -> std::invoke_result_t<F, T&&> {
    if (isError()) {
      using Ret = std::invoke_result_t<F, T&&>;
      return Ret(StatusUnexpected(issue_.message));
    }
    return std::invoke(std::forward<F>(f), std::move(*value_));
  }

  template <typename F>
  auto transform(F&& f) const& -> decltype(map(std::forward<F>(f))) {
    return map(std::forward<F>(f));
  }

  template <typename F>
  auto transform(F&& f) && -> decltype(std::move(*this).map(std::forward<F>(f))) {
    return std::move(*this).map(std::forward<F>(f));
  }

  template <typename F>
  auto or_else(F&& f) const& -> std::invoke_result_t<F, const StatusIssue&> {
    if (!isError()) {
      return *this;
    }
    return std::invoke(std::forward<F>(f), issue_);
  }

  template <typename F>
  auto or_else(F&& f) && -> std::invoke_result_t<F, StatusIssue&&> {
    if (!isError()) {
      return std::move(*this);
    }
    return std::invoke(std::forward<F>(f), std::move(issue_));
  }

  friend bool operator==(const Result& lhs, const Result& rhs) {
    if (lhs.level_ != rhs.level_) {
      return false;
    }
    if (lhs.isError()) {
      return lhs.issue_ == rhs.issue_;
    }
    if (lhs.isWarn()) {
      return lhs.issue_ == rhs.issue_ && lhs.value_ == rhs.value_;
    }
    return lhs.value_ == rhs.value_;
  }

 private:
  Result() = default;

  StatusLevel level_ = StatusLevel::Error;
  std::optional<T> value_;
  StatusIssue issue_;
};

template <>
class Result<void, StatusSeverity> {
 public:
  static constexpr bool uses_builtin_status = true;
  using value_type = void;
  using error_type = StatusIssue;

  Result() : level_(StatusLevel::Ok) {}

  Result(StatusUnexpected err) : level_(StatusLevel::Error), issue_(err.issue()) {}

  template <typename U>
  Result(Result<U, StatusSeverity>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  template <typename U, typename Err>
    requires(!detail::is_status_severity_v<Err>)  Result(Result<U, Err>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  Result(const Result&) = default;
  Result(Result&&) = default;
  Result& operator=(const Result&) = default;
  Result& operator=(Result&&) = default;

  static Result MakeOk() { return Result{}; }

  static Result MakeWarn(std::string message) {
    Result r;
    r.level_ = StatusLevel::Warn;
    r.issue_ = StatusIssue(StatusLevel::Warn, std::move(message));
    return r;
  }

  static Result MakeWarnLogged(std::string message, std::source_location where) {
    Result r = MakeWarn(std::move(message));
    log::detail::emit_status(StatusLevel::Warn, r.issue_, where);
    return r;
  }

  static Result MakeError(StatusIssue issue) {
    Result r;    r.level_ = StatusLevel::Error;
    r.issue_ = std::move(issue);
    r.issue_.level = StatusLevel::Error;
    return r;
  }

  static Result MakeError(std::string message) {
    return MakeError(StatusIssue(StatusLevel::Error, std::move(message)));
  }

  [[nodiscard]] StatusLevel level() const noexcept { return level_; }
  [[nodiscard]] bool isOk() const noexcept { return level_ == StatusLevel::Ok; }
  [[nodiscard]] bool isWarn() const noexcept { return level_ == StatusLevel::Warn; }
  [[nodiscard]] bool isError() const noexcept { return level_ == StatusLevel::Error; }
  [[nodiscard]] bool is_ok() const noexcept { return isOk(); }
  [[nodiscard]] bool is_warn() const noexcept { return isWarn(); }
  [[nodiscard]] bool is_err() const noexcept { return isError(); }
  [[nodiscard]] bool has_value() const noexcept { return !isError(); }
  explicit operator bool() const noexcept { return has_value(); }

  void value() const {
    if (isError()) {
      detail::throw_bad_access(issue_);
    }
  }

  void unwrap() const { value(); }

  [[nodiscard]] const StatusIssue& error() const {
    if (!isError()) {
      detail::throw_bad_access(issue_);
    }
    return issue_;
  }

  [[nodiscard]] const StatusIssue& warning() const {
    if (!isWarn()) {
      detail::throw_bad_access(issue_);
    }
    return issue_;
  }

  template <typename F>
  auto and_then(F&& f) const -> decltype(f()) {
    if (isError()) {
      return decltype(f())(StatusUnexpected(issue_.message));
    }
    return f();
  }

  template <typename F>
  auto map_err(F&& f) const -> Result<void, StatusSeverity> {
    if (!isError()) {
      return *this;
    }
    return MakeError(std::invoke(std::forward<F>(f), issue_));
  }

  template <typename F>
  auto or_else(F&& f) const -> std::invoke_result_t<F, const StatusIssue&> {
    if (!isError()) {
      return *this;
    }
    return std::invoke(std::forward<F>(f), issue_);
  }

  friend bool operator==(const Result& lhs, const Result& rhs) {
    if (lhs.level_ != rhs.level_) {
      return false;
    }
    if (lhs.isError() || lhs.isWarn()) {
      return lhs.issue_ == rhs.issue_;
    }
    return true;
  }
 private:
  StatusLevel level_ = StatusLevel::Error;
  StatusIssue issue_;
};

// --- Custom error type: std::expected wrapper ---

template <typename E>
  requires(!detail::is_status_severity_v<E>)
class Result<void, E> {
 public:
  static constexpr bool uses_builtin_status = false;
  using value_type = void;
  using error_type = E;

  Result() = default;

  template <typename U>
  Result(Result<U, StatusSeverity>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  Result(std::unexpected<E> err) : data_(std::move(err)) {}

  template <typename U>    requires std::constructible_from<E, U>
  Result(std::unexpected<U> err) : data_(std::unexpected<E>(std::move(err).error())) {}

  Result(TypedUnexpected<E>&& err) : data_(std::unexpected<E>(std::move(err).release_error())) {}

  template <typename U, typename F>
    requires(!std::is_same_v<Result<void, E>, Result<U, F>>)
  Result(Result<U, F>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  [[nodiscard]] bool has_value() const noexcept { return data_.has_value(); }
  [[nodiscard]] bool isError() const noexcept { return !data_.has_value(); }
  [[nodiscard]] bool isWarn() const noexcept { return false; }
  [[nodiscard]] bool isOk() const noexcept { return data_.has_value(); }
  [[nodiscard]] bool is_ok() const noexcept { return isOk(); }
  [[nodiscard]] bool is_warn() const noexcept { return isWarn(); }
  [[nodiscard]] bool is_err() const noexcept { return isError(); }
  explicit operator bool() const noexcept { return data_.has_value(); }

  void value() const {
    if (!data_.has_value()) {
      throw std::bad_expected_access<E>(data_.error());
    }
  }
  void unwrap() const { value(); }

  template <typename NewE = E>
  [[nodiscard]] Result<void, NewE> cast() && {
    return detail::convert_result<Result<void, NewE>>(std::move(*this));
  }

  [[nodiscard]] const E& error() const& { return data_.error(); }
  [[nodiscard]] E& error() & { return data_.error(); }
  [[nodiscard]] E&& error() && { return std::move(data_).error(); }

  template <typename F>
  auto and_then(F&& f) const -> decltype(f()) {
    if (!data_.has_value()) {
      return decltype(f())(std::unexpected<E>(data_.error()));
    }
    return f();
  }

  template <typename F>
  auto map_err(F&& f) const -> Result<void, std::invoke_result_t<F, const E&>> {
    using NewE = std::invoke_result_t<F, const E&>;
    if (data_.has_value()) {
      return Result<void, NewE>{};
    }    return Result<void, NewE>(std::unexpected<NewE>(std::invoke(std::forward<F>(f), data_.error())));
  }

  template <typename F>
  auto or_else(F&& f) const -> std::invoke_result_t<F, const E&> {
    if (data_.has_value()) {
      return *this;
    }
    return std::invoke(std::forward<F>(f), data_.error());
  }

  friend bool operator==(const Result& lhs, const Result& rhs) { return lhs.data_ == rhs.data_; }

 private:
  std::expected<void, E> data_;
};

template <typename T, typename E>
  requires(!detail::is_status_severity_v<E>)
class Result<T, E> {
 public:
  static constexpr bool uses_builtin_status = false;
  using value_type = T;
  using error_type = E;
  Result() = default;

  template <typename U>
    requires(std::constructible_from<T, U> &&
             !detail::is_propagation_payload_v<std::remove_cvref_t<U>>)
  Result(U&& value) : data_(std::forward<U>(value)) {}

  template <typename U>
  Result(Result<U, StatusSeverity>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  Result(std::unexpected<E> err) : data_(std::move(err)) {}

  template <typename U>
    requires std::constructible_from<E, U>
  Result(std::unexpected<U> err) : data_(std::unexpected<E>(std::move(err).error())) {}

  Result(TypedUnexpected<E>&& err) : data_(std::unexpected<E>(std::move(err).release_error())) {}

  template <typename U, typename F>
    requires(!std::is_same_v<Result<T, E>, Result<U, F>>)
  Result(Result<U, F>&& other)
      : Result(static_cast<Result&&>(detail::convert_result<Result>(std::move(other)))) {}

  [[nodiscard]] bool has_value() const noexcept { return data_.has_value(); }  [[nodiscard]] bool isError() const noexcept { return !data_.has_value(); }
  [[nodiscard]] bool isWarn() const noexcept {
    if (!data_.has_value()) {
      return false;
    }
    if constexpr (error_type_warn_opt_in_v<E>) {
      return detail::value_indicates_warning(data_.value());
    }
    return false;
  }
  [[nodiscard]] bool isOk() const noexcept { return has_value() && !isWarn(); }
  [[nodiscard]] bool is_ok() const noexcept { return isOk(); }
  [[nodiscard]] bool is_warn() const noexcept { return isWarn(); }
  [[nodiscard]] bool is_err() const noexcept { return isError(); }
  explicit operator bool() const noexcept { return has_value(); }

  [[nodiscard]] T& value() & { return data_.value(); }
  [[nodiscard]] const T& value() const& { return data_.value(); }
  [[nodiscard]] T&& value() && { return std::move(data_).value(); }

  [[nodiscard]] T& unwrap() & { return value(); }
  [[nodiscard]] const T& unwrap() const& { return value(); }
  [[nodiscard]] T&& unwrap() && { return std::move(*this).value(); }

  [[nodiscard]] const E& error() const& { return data_.error(); }  [[nodiscard]] E& error() & { return data_.error(); }
  [[nodiscard]] E&& error() && { return std::move(data_).error(); }

  [[nodiscard]] T value_or(T default_value) const& {
    return data_.value_or(std::move(default_value));
  }

  [[nodiscard]] T value_or(T default_value) && {
    return data_.has_value() ? std::move(data_).value() : std::move(default_value);
  }

  [[nodiscard]] T unwrap_or(T default_value) const& { return value_or(std::move(default_value)); }
  [[nodiscard]] T unwrap_or(T default_value) && { return std::move(*this).value_or(std::move(default_value)); }

  template <typename U, typename NewE = E>
    requires(!std::is_same_v<Result<U, NewE>, Result<T, E>>)
  [[nodiscard]] Result<U, NewE> cast() && {
    return detail::convert_result<Result<U, NewE>>(std::move(*this));
  }

  template <typename F>
  auto map(F&& f) const& -> Result<std::invoke_result_t<F, const T&>, E> {
    using U = std::invoke_result_t<F, const T&>;
    if (!data_.has_value()) {
      return Result<U, E>(std::unexpected<E>(data_.error()));    }
    return Result<U, E>(std::invoke(std::forward<F>(f), data_.value()));
  }

  template <typename F>
  auto map(F&& f) && -> Result<std::invoke_result_t<F, T&&>, E> {
    using U = std::invoke_result_t<F, T&&>;
    if (!data_.has_value()) {
      return Result<U, E>(std::unexpected<E>(std::move(data_).error()));
    }
    return Result<U, E>(std::invoke(std::forward<F>(f), std::move(data_).value()));
  }

  template <typename F>
  auto map_err(F&& f) const& -> Result<T, std::invoke_result_t<F, const E&>> {
    using NewE = std::invoke_result_t<F, const E&>;
    if (data_.has_value()) {
      return Result<T, NewE>(data_.value());
    }
    return Result<T, NewE>(std::unexpected<NewE>(std::invoke(std::forward<F>(f), data_.error())));
  }

  template <typename F>
  auto map_err(F&& f) && -> Result<T, std::invoke_result_t<F, E&&>> {
    using NewE = std::invoke_result_t<F, E&&>;
    if (data_.has_value()) {
      return Result<T, NewE>(std::move(data_).value());
    }
    return Result<T, NewE>(
        std::unexpected<NewE>(std::invoke(std::forward<F>(f), std::move(data_).error())));
  }

  template <typename F>
  auto and_then(F&& f) const& -> std::invoke_result_t<F, const T&> {
    if (!data_.has_value()) {
      using Ret = std::invoke_result_t<F, const T&>;
      return Ret(std::unexpected<E>(data_.error()));
    }
    return std::invoke(std::forward<F>(f), data_.value());
  }

  template <typename F>
  auto and_then(F&& f) && -> std::invoke_result_t<F, T&&> {
    if (!data_.has_value()) {
      using Ret = std::invoke_result_t<F, T&&>;
      return Ret(std::unexpected<E>(std::move(data_).error()));
    }
    return std::invoke(std::forward<F>(f), std::move(data_).value());
  }

  template <typename F>
  auto transform(F&& f) const& -> decltype(map(std::forward<F>(f))) {
    return map(std::forward<F>(f));
  }

  template <typename F>
  auto transform(F&& f) && -> decltype(std::move(*this).map(std::forward<F>(f))) {
    return std::move(*this).map(std::forward<F>(f));
  }

  template <typename F>
  auto or_else(F&& f) const& -> std::invoke_result_t<F, const E&> {
    if (data_.has_value()) {
      return *this;
    }
    return std::invoke(std::forward<F>(f), data_.error());
  }

  template <typename F>
  auto or_else(F&& f) && -> std::invoke_result_t<F, E&&> {
    if (data_.has_value()) {
      return std::move(*this);
    }
    return std::invoke(std::forward<F>(f), std::move(data_).error());
  }
  friend bool operator==(const Result& lhs, const Result& rhs) { return lhs.data_ == rhs.data_; }

 private:
  std::expected<T, E> data_;
};

// --- Helpers ---

namespace detail {

template <typename T, typename = void>
inline constexpr bool is_error_message_arg_v = false;

template <typename T>
inline constexpr bool is_error_message_arg_v<T, std::enable_if_t<std::is_same_v<std::remove_cvref_t<T>, std::string>>>
    = true;

template <typename T>
inline constexpr bool is_error_message_arg_v<T, std::enable_if_t<std::is_same_v<std::remove_cvref_t<T>, std::string_view>>>
    = true;

template <typename T>
  requires std::convertible_to<T, const char*>
inline constexpr bool is_error_message_arg_v<T, void> = true;
template <typename T>
inline constexpr bool is_deduced_custom_error_arg_v =
    !is_status_severity_v<std::remove_cvref_t<T>> && !is_error_message_arg_v<T> &&
    !std::is_arithmetic_v<std::remove_cvref_t<T>>;

inline StatusIssue make_error_issue(std::string message) {
  return StatusIssue(StatusLevel::Error, std::move(message));
}

inline void log_new_error(const StatusIssue& issue, std::source_location where) {
  log::detail::emit_status(StatusLevel::Error, issue, where);
}

inline void log_ok_debug(std::string message, std::source_location where) {
  StatusIssue issue(StatusLevel::Ok, std::move(message));
  log::detail::emit_status(StatusLevel::Ok, issue, where);
}

inline StatusUnexpected make_logged_error(std::string message, std::source_location where) {
  StatusIssue issue = make_error_issue(std::move(message));
  log_new_error(issue, where);
  return StatusUnexpected(std::move(issue.message));
}

template <typename... Args>
struct located_format {
  std::format_string<Args...> fmt;
  std::source_location loc;

  template <class S>
    requires std::convertible_to<const S&, std::string_view>
  consteval located_format(const S& s, std::source_location l = std::source_location::current())
      : fmt(s), loc(l) {}
};

template <typename... Args, typename... FmtArgs>
[[nodiscard]] inline std::string format_located(const located_format<Args...>& fmt,
                                                FmtArgs&&... args) {
  return std::format(fmt.fmt, std::forward<FmtArgs>(args)...);
}

}  // namespace detail

[[nodiscard]] inline StatusUnexpected Error(
    std::source_location loc = std::source_location::current()) {
  return detail::make_logged_error("", loc);
}

[[nodiscard]] inline StatusUnexpected Error(std::string message,
                                            std::source_location loc = std::source_location::current()) {
  return detail::make_logged_error(std::move(message), loc);
}

[[nodiscard]] inline StatusUnexpected Error(const char* message,
                                            std::source_location loc = std::source_location::current()) {
  return detail::make_logged_error(message ? message : "", loc);
}

template <typename... Args>
  requires(sizeof...(Args) > 0)
[[nodiscard]] inline StatusUnexpected Error(
    detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  return detail::make_logged_error(detail::format_located(fmt, std::forward<Args>(args)...), fmt.loc);
}

template <typename E, typename... Args>
  requires(!detail::is_status_severity_v<E> && sizeof...(Args) > 1 &&
           std::constructible_from<E, Args...>)
[[nodiscard]] TypedUnexpected<E> Error(Args&&... args,
                                       std::source_location loc = std::source_location::current()) {
  return TypedUnexpected<E>(E(std::forward<Args>(args)...), loc);
}

template <typename E>  requires(detail::is_deduced_custom_error_arg_v<E>)
[[nodiscard]] TypedUnexpected<std::remove_cvref_t<E>> Error(
    E&& error, std::source_location loc = std::source_location::current()) {
  return TypedUnexpected<std::remove_cvref_t<E>>(std::forward<E>(error), loc);
}

template <typename T, typename E = StatusSeverity>
  requires(!std::is_void_v<T>)
[[nodiscard]] Result<T, E> Ok(T value) {
  if constexpr (detail::is_status_severity_v<E>) {
    return Result<T, StatusSeverity>::MakeOk(std::move(value));
  } else {
    return Result<T, E>(std::move(value));
  }
}

template <typename T, typename... Args>
  requires(!std::is_void_v<T> && sizeof...(Args) > 0)
[[nodiscard]] Result<T, StatusSeverity> Ok(
    T value, detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  detail::log_ok_debug(detail::format_located(fmt, std::forward<Args>(args)...), fmt.loc);
  return Result<T, StatusSeverity>::MakeOk(std::move(value));
}

template <typename... Args>
  requires(sizeof...(Args) > 0)
[[nodiscard]] Result<void, StatusSeverity> Ok(
    detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  detail::log_ok_debug(detail::format_located(fmt, std::forward<Args>(args)...), fmt.loc);
  return Result<void, StatusSeverity>::MakeOk();
}

template <typename E = StatusSeverity>
[[nodiscard]] Result<void, E> Ok() {
  if constexpr (detail::is_status_severity_v<E>) {
    return Result<void, StatusSeverity>::MakeOk();
  } else {
    return Result<void, E>{};
  }
}

template <typename T>
  requires(!std::is_void_v<T>)
[[nodiscard]] Result<T, StatusSeverity> Warn(T value, std::string_view message,
                                             std::source_location loc = std::source_location::current()) {
  return Result<T, StatusSeverity>::MakeWarnLogged(std::move(value), std::string(message), loc);
}

template <typename T, typename... Args>
  requires(!std::is_void_v<T> && sizeof...(Args) > 0)
[[nodiscard]] Result<T, StatusSeverity> Warn(
    T value, detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  return Result<T, StatusSeverity>::MakeWarnLogged(
      std::move(value), detail::format_located(fmt, std::forward<Args>(args)...), fmt.loc);
}

[[nodiscard]] inline Result<void, StatusSeverity> Warn(
    std::string_view message, std::source_location loc = std::source_location::current()) {
  return Result<void, StatusSeverity>::MakeWarnLogged(std::string(message), loc);
}

template <typename... Args>
  requires(sizeof...(Args) > 0)
[[nodiscard]] Result<void, StatusSeverity> Warn(
    detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  return Result<void, StatusSeverity>::MakeWarnLogged(
      detail::format_located(fmt, std::forward<Args>(args)...), fmt.loc);
}

}  // namespace result

/// Optional alias; expands to the same arguments as the plain formatted overloads.
#define RESULT_FORMAT(fmt, ...) fmt, __VA_ARGS__

// --- TRY macro ---
#if defined(RESULT_TRY_DISABLED)

#define TRY(expr) static_assert(false, "TRY is disabled on this compiler; see README.")

#elif defined(__GNUC__) || defined(__clang__)

#define TRY(expr)                                                                                 \
  (__extension__({                                                                               \
    const std::source_location __result_try_at = std::source_location::current();                 \
    auto __result_try_eval = (expr);                                                              \
    if (result::detail::try_should_propagate(__result_try_eval)) {                                \
      return result::detail::try_propagate(std::move(__result_try_eval), __result_try_at);        \
    }                                                                                             \
    result::detail::try_unwrap_value(std::move(__result_try_eval));                               \
  }))

#else

#define TRY(expr)                                                                                 \
  static_assert(                                                                                  \
      sizeof(expr) == 0,                                                                          \
      "TRY(expr) as an expression requires GCC or Clang statement expressions. "                  \
      "On MSVC use TRY_STMT/TRY_ASSIGN or clang-cl. See README.")

#endif

#define TRY_STMT(expr)                                                                            \
  do {                                                                                            \
    const std::source_location __result_try_at = std::source_location::current();                 \
    auto __result_try_eval = (expr);                                                              \
    if (result::detail::try_should_propagate(__result_try_eval)) {                                \
      return result::detail::try_propagate(std::move(__result_try_eval), __result_try_at);        \
    }                                                                                             \
  } while (0)

#define TRY_ASSIGN(var, expr)                                                                     \
  do {                                                                                            \
    const std::source_location __result_try_at = std::source_location::current();                 \
    auto __result_try_eval = (expr);                                                              \
    if (result::detail::try_should_propagate(__result_try_eval)) {                                \
      return result::detail::try_propagate(std::move(__result_try_eval), __result_try_at);        \
    }                                                                                             \
    (var) = std::move(__result_try_eval).value();                                                 \
  } while (0)

// 1 when `TRY(expr)` works as an expression (GCC/Clang statement expressions).
#if defined(__GNUC__) || defined(__clang__)
#define RESULT_TRY_EXPRESSION 1
#else
#define RESULT_TRY_EXPRESSION 0
#endif
