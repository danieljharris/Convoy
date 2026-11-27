#pragma once

#include "custom_ops.hpp"
#include "pointer.hpp"

#include <result/result.hpp>

namespace json_migrate {

using result::Error;
using result::Ok;
using result::Result;

inline MigrateResult<void> apply_op(Json& doc, const Json& op) {
  if (!op.is_object() || !op.contains("op")) {
    return migrate_fail<void>("op object must contain 'op'", "unknown");
  }
  const std::string kind = op.at("op").get<std::string>();

  if (kind == "set") {
    const auto path = op.at("path").get<std::string>();
    return pointer::set_at(doc, path, op.at("value"));
  }
  if (kind == "remove") {
    return pointer::remove_at(doc, op.at("path").get<std::string>());
  }
  if (kind == "copy" || kind == "move") {
    const auto from = op.at("from").get<std::string>();
    const auto to = op.at("to").get<std::string>();
    auto value = pointer::get_value(doc, from);
    if (value.isError()) {
      return migrate_fail<void>(value.error());
    }
    auto set = pointer::set_at(doc, to, value.value());
    if (set.isError()) {
      return set;
    }
    if (kind == "move") {
      auto removed = pointer::remove_at(doc, from);
      if (removed.isError()) {
        return removed;
      }
    }
    return {};
  }
  if (kind == "rename") {
    const auto from = op.at("from").get<std::string>();
    const auto to = op.at("to").get<std::string>();
    auto value = pointer::get_value(doc, from);
    if (value.isError()) {
      return migrate_fail<void>(value.error());
    }
    auto set = pointer::set_at(doc, to, std::move(value.value()));
    if (set.isError()) {
      return set;
    }
    return pointer::remove_at(doc, from);
  }
  if (kind == "set_if_absent") {
    const auto path = op.at("path").get<std::string>();
    auto existing = pointer::resolve_ptr(doc, path);
    if (!existing.isError()) {
      return {};
    }
    return pointer::set_at(doc, path, op.at("value"));
  }
  if (kind == "derive_enum") {
    const auto path = op.at("path").get<std::string>();
    const auto& map = op.at("map");
    if (!map.is_object()) {
      return migrate_fail<void>("derive_enum.map must be an object", kind, path);
    }
    auto current = pointer::get_value(doc, path);
    if (current.isError()) {
      return migrate_fail<void>(current.error());
    }
    const Json& current_val = current.value();
    const std::string key =
        current_val.is_string() ? current_val.get<std::string>() : current_val.dump();
    if (!map.contains(key)) {
      return migrate_fail<void>("derive_enum: unmapped value '" + key + "'", kind, path);
    }
    return pointer::set_at(doc, path, map.at(key));
  }
  if (kind == "custom") {
    const std::string name = op.at("name").get<std::string>();
    const auto& registry = custom_op_registry();
    const auto it = registry.find(name);
    if (it == registry.end()) {
      return migrate_fail<void>("unknown custom op: " + name, kind);
    }
    return it->second(doc, op);
  }
  return migrate_fail<void>("unknown op: " + kind, kind);
}

inline Result<Json> apply_migration_doc(Json doc, const Json& migration) {
  if (!migration.is_object()) {
    return Error("migration must be an object");
  }
  if (!migration.contains("ops") || !migration.at("ops").is_array()) {
    return Error("migration.ops must be an array");
  }
  for (const auto& op : migration.at("ops")) {
    auto applied = apply_op(doc, op);
    if (applied.isError()) {
      const auto& err = applied.error();
      std::string msg = err.message;
      if (!err.op.empty()) {
        msg += " (op=" + err.op + ")";
      }
      if (!err.pointer.empty()) {
        msg += " at " + err.pointer;
      }
      return Error(std::move(msg));
    }
  }
  return Ok(std::move(doc));
}

}  // namespace json_migrate