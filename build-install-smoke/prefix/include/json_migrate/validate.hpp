#pragma once

#include "chain.hpp"

namespace json_migrate {

inline Result<void> validate_migration_shape(const Json& migration) {
  static const char* required[] = {"id", "from_version", "to_version", "ops"};
  for (const char* key : required) {
    if (!migration.contains(key)) {
      return Error(std::string("migration missing '") + key + "'");
    }
  }
  if (!migration.at("ops").is_array()) {
    return Error("migration.ops must be array");
  }
  return Ok();
}

inline Result<void> validate_chain(const Json& chain) {
  if (!chain.is_object()) {
    return Error("chain must be object");
  }
  if (!chain.contains("chain_id")) {
    return Error("chain missing chain_id");
  }
  auto migrations_r = load_chain_migrations(chain);
  if (migrations_r.isError()) {
    return Error(migrations_r.error().message);
  }
  const std::vector<Json>& migrations = migrations_r.value();
  for (const auto& m : migrations) {
    auto shape = validate_migration_shape(m);
    if (shape.isError()) {
      return Error(shape.error().message);
    }
    auto from_r = migration_from_version(m);
    if (from_r.isError()) {
      return Error(from_r.error().message);
    }
    auto to_r = migration_to_version(m);
    if (to_r.isError()) {
      return Error(to_r.error().message);
    }
    const int from_v = from_r.value();
    const int to_v = to_r.value();
    if (to_v != from_v + 1) {
      return Error("migration '" + m.at("id").get<std::string>() + "' must advance by 1 (" +
                   std::to_string(from_v) + " -> " + std::to_string(to_v) + ")");
    }
  }
  return Ok();
}

}  // namespace json_migrate