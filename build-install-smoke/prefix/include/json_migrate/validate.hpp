#pragma once

#include "chain.hpp"
#include "derive_enum.hpp"

#include <string>
#include <vector>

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

inline Result<void> validate_op_shape(const Json& op) {
  if (!op.is_object() || !op.contains("op")) {
    return Error("op must be an object with op");
  }
  const std::string kind = op.at("op").get<std::string>();
  if (kind == "derive_enum") {
    return validate_derive_enum_op(op, nullptr);
  }
  return Ok();
}

inline Result<std::vector<std::string>> validate_migration(const Json& migration) {
  auto shape = validate_migration_shape(migration);
  if (shape.isError()) {
    return Error(shape.error().message);
  }
  std::vector<std::string> warnings;
  for (const auto& op : migration.at("ops")) {
    auto op_v = validate_op_shape(op);
    if (op_v.isError()) {
      return Error(op_v.error().message);
    }
    if (op.is_object() && op.at("op").get<std::string>() == "derive_enum") {
      auto w = derive_enum_validation_warnings(op);
      warnings.insert(warnings.end(), w.begin(), w.end());
    }
  }
  return Ok(std::move(warnings));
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
    auto mig = validate_migration(m);
    if (mig.isError()) {
      return Error(mig.error().message);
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

inline Result<std::vector<std::string>> validate_chain_with_warnings(const Json& chain) {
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
  std::vector<std::string> all_warnings;
  for (const auto& m : migrations_r.value()) {
    auto mig = validate_migration(m);
    if (mig.isError()) {
      return Error(mig.error().message);
    }
    const std::vector<std::string>& w = mig.value();
    all_warnings.insert(all_warnings.end(), w.begin(), w.end());
  }
  return Ok(std::move(all_warnings));
}

}  // namespace json_migrate