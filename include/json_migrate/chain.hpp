#pragma once

#include "apply.hpp"

#include <unordered_map>
#include <vector>

namespace json_migrate {

inline Result<int> migration_from_version(const Json& migration) {
  if (!migration.contains("fromVersion")) {
    return Error("migration missing fromVersion");
  }
  return migration.at("fromVersion").get<int>();
}

inline Result<int> migration_to_version(const Json& migration) {
  if (!migration.contains("toVersion")) {
    return Error("migration missing toVersion");
  }
  return migration.at("toVersion").get<int>();
}

inline Result<std::vector<Json>> load_migrations(const Json& migrations) {
  if (!migrations.is_array()) {
    return Error("migrations must be a JSON array");
  }
  std::vector<Json> list;
  list.reserve(migrations.size());
  for (const auto& item : migrations) {
    list.push_back(item);
  }
  return Ok(std::move(list));
}

inline Result<std::vector<const Json*>> plan_chain(const Json& migrations, int from_version, int to_version) {
  if (from_version == to_version) {
    return Ok(std::vector<const Json*>{});
  }
  if (from_version > to_version) {
    return Error("downgrades are not supported");
  }
  if (!migrations.is_array()) {
    return Error("migrations must be a JSON array");
  }
  const Json& arr = migrations;
  std::vector<const Json*> plan;
  int current = from_version;
  while (current < to_version) {
    const Json* step = nullptr;
    for (const auto& m : arr) {
      if (!m.contains("fromVersion")) {
        continue;
      }
      if (m.at("fromVersion").get<int>() == current) {
        step = &m;
        break;
      }
    }
    if (step == nullptr) {
      return Error("no migration from version " + std::to_string(current));
    }
    const int next = step->at("toVersion").get<int>();
    if (next <= current) {
      return Error("non-incremental migration " + std::to_string(current) + " -> " + std::to_string(next));
    }
    plan.push_back(step);
    current = next;
  }
  if (current != to_version) {
    return Error("chain does not reach target version " + std::to_string(to_version));
  }
  return Ok(std::move(plan));
}

inline Result<void> bump_document_version(Json& doc, const std::string& version_path, int to_version) {
  auto set = pointer::set_at(doc, version_path, to_version);
  if (set.isError()) {
    return Error(set.error().message);
  }
  return Ok();
}

}  // namespace json_migrate