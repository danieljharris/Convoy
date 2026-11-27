#pragma once

/// Opt-in numeric `Code` error type for `Result<T, Code>`. Not included by `<result/result.hpp>`.
#include <result/result.hpp>

#include <format>
#include <ostream>
#include <string>
#include <type_traits>

namespace result {

/// HTTP-style (or app-specific) numeric code with optional message. Use as `Result<T, Code>`.
struct Code {
  int value = 0;
  std::string message;

  constexpr Code() = default;
  constexpr explicit Code(int v) : value(v) {}
  Code(int v, std::string msg) : value(v), message(std::move(msg)) {}

  [[nodiscard]] bool operator==(const Code& other) const {
    return value == other.value && message == other.message;
  }
};

inline std::ostream& operator<<(std::ostream& os, const Code& c) {
  if (!c.message.empty()) {
    return os << c.value << ": " << c.message;
  }
  return os << c.value;
}

template <>
struct error_convert<Code, StatusIssue> {
  static Code convert(const StatusIssue& issue) { return Code{0, issue.message}; }
};

template <>
struct error_convert<StatusIssue, Code> {
  static StatusIssue convert(const Code& c) {
    if (!c.message.empty()) {
      return StatusIssue(StatusLevel::Error, std::format("{}: {}", c.value, c.message));
    }
    return StatusIssue(StatusLevel::Error, std::format("code {}", c.value));
  }
};

namespace code_detail {

inline std::string format_for_log(const Code& c) {
  if (!c.message.empty()) {
    return std::format("{}: {}", c.value, c.message);
  }
  return std::format("code {}", c.value);
}

inline void log_code_error(const Code& c, std::source_location where) {
  StatusIssue issue(StatusLevel::Error, format_for_log(c));
  log::detail::emit_status(StatusLevel::Error, issue, where);
}

inline Code make_logged_code(Code c, std::source_location where) {
  log_code_error(c, where);
  return c;
}

}  // namespace code_detail

[[nodiscard]] inline TypedUnexpected<Code> Error(
    Code code, std::source_location loc = std::source_location::current()) {
  return TypedUnexpected<Code>(code_detail::make_logged_code(std::move(code), loc), loc);
}

[[nodiscard]] inline TypedUnexpected<Code> Error(
    int value, std::source_location loc = std::source_location::current()) {
  return Error(Code{value}, loc);
}

template <typename... Args>
  requires(sizeof...(Args) > 0)
[[nodiscard]] inline TypedUnexpected<Code> Error(
    int value, detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  Code c{value, detail::format_located(fmt, std::forward<Args>(args)...)};
  return Error(std::move(c), fmt.loc);
}

template <typename... Args>
  requires(sizeof...(Args) > 0)
[[nodiscard]] inline TypedUnexpected<Code> Error(
    detail::located_format<std::type_identity_t<Args>...> fmt, Args&&... args) {
  Code c{0, detail::format_located(fmt, std::forward<Args>(args)...)};
  return Error(std::move(c), fmt.loc);
}

}  // namespace result
