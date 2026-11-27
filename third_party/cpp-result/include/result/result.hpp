#pragma once

#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace result {

struct StatusSeverity {};

struct StatusIssue {
  std::string message;

  StatusIssue() = default;
  explicit StatusIssue(std::string msg) : message(std::move(msg)) {}
  [[nodiscard]] bool operator==(const StatusIssue& other) const = default;
};

class StatusUnexpected {
 public:
  explicit StatusUnexpected(std::string message) : message_(std::move(message)) {}
  [[nodiscard]] const std::string& message() const noexcept { return message_; }

 private:
  std::string message_;
};

template <typename T, typename E = StatusSeverity>
class Result;

namespace detail {

template <typename R>
auto try_unwrap_value(R&& r) {
  using Raw = std::remove_cvref_t<R>;
  if constexpr (std::is_void_v<typename Raw::value_type>) {
    return;
  } else {
    return std::forward<R>(r).value();
  }
}

}  // namespace detail

template <typename T>
class Result<T, StatusSeverity> {
 public:
  static constexpr bool uses_builtin_status = true;
  using value_type = T;
  using error_type = StatusIssue;

  Result() = default;

  template <typename U>
    requires std::constructible_from<T, U>
  Result(U&& value) : data_(std::in_place_index<0>, std::forward<U>(value)) {}

  Result(StatusUnexpected err)
      : data_(std::in_place_index<1>, StatusIssue(err.message())) {}

  static Result MakeOk(T value) { return Result(std::move(value)); }
  static Result MakeError(std::string message) { return Result(StatusUnexpected(std::move(message))); }
  static Result MakeError(StatusIssue issue) {
    Result out;
    out.data_.template emplace<1>(std::move(issue));
    return out;
  }

  [[nodiscard]] bool isOk() const noexcept { return data_.index() == 0; }
  [[nodiscard]] bool isWarn() const noexcept { return false; }
  [[nodiscard]] bool isError() const noexcept { return data_.index() == 1; }
  [[nodiscard]] bool has_value() const noexcept { return isOk(); }
  explicit operator bool() const noexcept { return has_value(); }

  [[nodiscard]] T& value() & { return std::get<0>(data_); }
  [[nodiscard]] const T& value() const& { return std::get<0>(data_); }
  [[nodiscard]] T&& value() && { return std::get<0>(std::move(data_)); }

  [[nodiscard]] const StatusIssue& error() const { return std::get<1>(data_); }

 private:
  std::variant<T, StatusIssue> data_{T{}};
};

template <>
class Result<void, StatusSeverity> {
 public:
  static constexpr bool uses_builtin_status = true;
  using value_type = void;
  using error_type = StatusIssue;

  Result() = default;
  Result(StatusUnexpected err) : errored_(true), issue_(err.message()) {}

  static Result MakeOk() { return {}; }
  static Result MakeError(std::string message) { return Result(StatusUnexpected(std::move(message))); }

  [[nodiscard]] bool isOk() const noexcept { return !errored_; }
  [[nodiscard]] bool isWarn() const noexcept { return false; }
  [[nodiscard]] bool isError() const noexcept { return errored_; }
  [[nodiscard]] bool has_value() const noexcept { return !errored_; }
  explicit operator bool() const noexcept { return has_value(); }

  void value() const {}

  [[nodiscard]] StatusIssue error() const { return StatusIssue(issue_); }

 private:
  bool errored_{false};
  std::string issue_;
};

[[nodiscard]] inline StatusUnexpected Error(std::string message) {
  return StatusUnexpected(std::move(message));
}

[[nodiscard]] inline StatusUnexpected Error(const char* message) {
  return StatusUnexpected(message ? message : "");
}

template <typename T>
[[nodiscard]] Result<T, StatusSeverity> Ok(T value) {
  return Result<T, StatusSeverity>::MakeOk(std::move(value));
}

[[nodiscard]] inline Result<void, StatusSeverity> Ok() { return Result<void, StatusSeverity>::MakeOk(); }

template <typename E>
class TypedUnexpected {
 public:
  explicit TypedUnexpected(E error) : error_(std::move(error)) {}
  [[nodiscard]] E release_error() && { return std::move(error_); }

  template <typename T>
  [[nodiscard]] operator Result<T, E>() && {
    return Result<T, E>(std::move(*this));
  }

 private:
  E error_;
};

template <typename T, typename E>
  requires(!std::is_same_v<E, StatusSeverity>)
class Result<T, E> {
 public:
  static constexpr bool uses_builtin_status = false;
  using value_type = T;
  using error_type = E;

  Result() = default;

  template <typename U>
    requires std::constructible_from<T, U>
  Result(U&& value) : data_(std::in_place_index<0>, std::forward<U>(value)) {}

  Result(TypedUnexpected<E>&& err) : data_(std::in_place_index<1>, std::move(err).release_error()) {}

  [[nodiscard]] bool isOk() const noexcept { return data_.index() == 0; }
  [[nodiscard]] bool isWarn() const noexcept { return false; }
  [[nodiscard]] bool isError() const noexcept { return data_.index() == 1; }
  [[nodiscard]] bool has_value() const noexcept { return isOk(); }
  explicit operator bool() const noexcept { return has_value(); }

  [[nodiscard]] T& value() & { return std::get<0>(data_); }
  [[nodiscard]] const T& value() const& { return std::get<0>(data_); }
  [[nodiscard]] T&& value() && { return std::get<0>(std::move(data_)); }
  [[nodiscard]] const E& error() const { return std::get<1>(data_); }

  template <typename U>
  [[nodiscard]] Result<U, E> cast() && {
    if (isError()) {
      return Result<U, E>(TypedUnexpected<E>(std::move(std::get<1>(data_))));
    }
    if constexpr (std::is_same_v<U, T>) {
      return Result<U, E>(std::move(std::get<0>(data_)));
    } else {
      return Result<U, E>(std::move(std::get<0>(data_)));
    }
  }

 private:
  std::variant<T, E> data_{T{}};
};

template <typename E>
  requires(!std::is_same_v<E, StatusSeverity>)
class Result<void, E> {
 public:
  static constexpr bool uses_builtin_status = false;
  using value_type = void;
  using error_type = E;

  Result() = default;
  explicit Result(TypedUnexpected<E>&& err) : errored_(true), error_(std::move(err).release_error()) {}

  [[nodiscard]] bool isOk() const noexcept { return !errored_; }
  [[nodiscard]] bool isWarn() const noexcept { return false; }
  [[nodiscard]] bool isError() const noexcept { return errored_; }
  [[nodiscard]] bool has_value() const noexcept { return !errored_; }

  void value() const {}

  [[nodiscard]] const E& error() const { return error_; }

 private:
  bool errored_{false};
  E error_{};
};

template <typename E, typename... Args>
[[nodiscard]] TypedUnexpected<E> Error(Args&&... args) {
  return TypedUnexpected<E>(E(std::forward<Args>(args)...));
}

}  // namespace result

#if defined(__GNUC__) || defined(__clang__)
#ifndef RESULT_TRY_EXPRESSION
#define RESULT_TRY_EXPRESSION 1
#endif
#else
#ifndef RESULT_TRY_EXPRESSION
#define RESULT_TRY_EXPRESSION 0
#endif
#endif

#if RESULT_TRY_EXPRESSION

#define TRY(expr)                                                                 \
  ({                                                                              \
    auto _result_try_value = (expr);                                              \
    if (_result_try_value.isError()) {                                            \
      return std::move(_result_try_value);                                        \
    }                                                                             \
    result::detail::try_unwrap_value(std::move(_result_try_value));               \
  })

#else

#define TRY_ASSIGN(lhs, expr)                                                     \
  do {                                                                            \
    auto _result_try_value = (expr);                                              \
    if (_result_try_value.isError()) {                                            \
      return std::move(_result_try_value);                                        \
    }                                                                             \
    lhs = result::detail::try_unwrap_value(std::move(_result_try_value));          \
  } while (0)

#define TRY_STMT(expr)                                                            \
  do {                                                                            \
    auto _result_try_value = (expr);                                              \
    if (_result_try_value.isError()) {                                            \
      return std::move(_result_try_value);                                        \
    }                                                                             \
  } while (0)

#endif