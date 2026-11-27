#pragma once

#include "chain.hpp"
#include "custom_ops.hpp"
#include "derive_enum.hpp"

#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace json_migrate {

inline Result<void> validate_migration_shape(const Json& migration) {
  static const char* required[] = {"fromVersion", "toVersion", "ops"};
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
  if (kind == "custom" && !op.contains("handler")) {
    return Error("custom op missing handler");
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

inline Result<void> validate_custom_handlers(const Json& migration) {
  for (const auto& op : migration.at("ops")) {
    if (!op.is_object() || op.at("op").get<std::string>() != "custom") {
      continue;
    }
    const std::string handler = op.at("handler").get<std::string>();
    if (custom_op_registry().find(handler) == custom_op_registry().end()) {
      return Error("missing handler: " + handler);
    }
  }
  return Ok();
}

inline Result<void> validate_migrations_structure(const Json& migrations) {
  if (!migrations.is_array()) {
    return Error("migrations must be array");
  }
  std::unordered_map<int, int> from_to;
  std::set<int> from_versions;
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
      return Error("version gap: migration must advance by 1 (" + std::to_string(from_v) + " -> " +
                   std::to_string(to_v) + ")");
    }
    if (from_to.contains(from_v)) {
      return Error("cycle: duplicate migration fromVersion " + std::to_string(from_v));
    }
    from_to[from_v] = to_v;
    from_versions.insert(from_v);
  }

  if (from_versions.empty()) {
    return Ok();
  }

  const int min_from = *from_versions.begin();
  int cursor = min_from;
  std::set<int> reachable;
  while (from_to.contains(cursor)) {
    reachable.insert(cursor);
    cursor = from_to.at(cursor);
  }

  for (int orphan : from_versions) {
    if (!reachable.contains(orphan)) {
      return Error("unreachable migration fromVersion " + std::to_string(orphan));
    }
  }
  return Ok();
}

inline Result<void> validate_migrations(const Json& migrations) {
  auto structure = validate_migrations_structure(migrations);
  if (structure.isError()) {
    return structure;
  }
  for (const auto& m : migrations) {
    auto handlers = validate_custom_handlers(m);
    if (handlers.isError()) {
      return handlers;
    }
  }
  return Ok();
}

inline Result<std::vector<std::string>> validate_migrations_with_warnings(const Json& migrations) {
  auto structure = validate_migrations_structure(migrations);
  if (structure.isError()) {
    return Error(structure.error().message);
  }
  std::vector<std::string> all_warnings;
  for (const auto& m : migrations) {
    auto mig = validate_migration(m);
    if (mig.isError()) {
      return Error(mig.error().message);
    }
    const std::vector<std::string>& w = mig.value();
    all_warnings.insert(all_warnings.end(), w.begin(), w.end());
    auto handlers = validate_custom_handlers(m);
    if (handlers.isError()) {
      return Error(handlers.error().message);
    }
  }
  return Ok(std::move(all_warnings));
}

}  // namespace json_migrate