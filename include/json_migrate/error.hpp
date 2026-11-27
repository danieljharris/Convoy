#pragma once

#include <nlohmann/json.hpp>
#include <result/result.hpp>
#include <string>
#include <utility>

namespace json_migrate {

struct MigrateError {
  std::string message;
  std::string op;
  std::string pointer;

  [[nodiscard]] bool operator==(const MigrateError& other) const = default;
};

using Json = nlohmann::json;

template <typename T>
using MigrateResult = result::Result<T, MigrateError>;

inline MigrateError make_error(std::string message, std::string op = {}, std::string pointer = {}) {
  return MigrateError{std::move(message), std::move(op), std::move(pointer)};
}

template <typename T>
inline MigrateResult<T> migrate_fail(MigrateError err) {
  return result::TypedUnexpected<MigrateError>(std::move(err));
}

template <typename T>
inline MigrateResult<T> migrate_fail(std::string message, std::string op = {}, std::string pointer = {}) {
  return migrate_fail<T>(make_error(std::move(message), std::move(op), std::move(pointer)));
}

}  // namespace json_migrate