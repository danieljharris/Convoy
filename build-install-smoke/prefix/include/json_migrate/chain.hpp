#pragma once

#include "apply.hpp"

#include <vector>

namespace json_migrate {

inline Result<int> migration_from_version(const Json& migration) {
  if (!migration.contains("from_version")) {
    return Error("migration missing from_version");
  }
  return migration.at("from_version").get<int>();
}

inline Result<int> migration_to_version(const Json& migration) {
  if (!migration.contains("to_version")) {
    return Error("migration missing to_version");
  }
  return migration.at("to_version").get<int>();
}

inline Result<std::vector<Json>> load_chain_migrations(const Json& chain) {
  if (!chain.is_object()) {
    return Error("chain must be an object");
  }
  if (!chain.contains("migrations") || !chain.at("migrations").is_array()) {
    return Error("chain.migrations must be an array");
  }
  std::vector<Json> migrations;
  for (const auto& item : chain.at("migrations")) {
    migrations.push_back(item);
  }
  return Ok(std::move(migrations));
}

inline Result<std::vector<const Json*>> plan_chain(const Json& chain, int from_version, int to_version) {
  if (from_version == to_version) {
    return Ok(std::vector<const Json*>{});
  }
  if (from_version > to_version) {
    return Error("downgrades are not supported");
  }
  if (!chain.is_object() || !chain.contains("migrations") || !chain.at("migrations").is_array()) {
    return Error("chain.migrations must be an array");
  }
  const Json& migrations = chain.at("migrations");
  std::vector<const Json*> plan;
  int current = from_version;
  while (current < to_version) {
    const Json* step = nullptr;
    for (const auto& m : migrations) {
      if (m.at("from_version").get<int>() == current) {
        step = &m;
        break;
      }
    }
    if (step == nullptr) {
      return Error("no migration from version " + std::to_string(current));
    }
    const int next = step->at("to_version").get<int>();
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

inline Result<Json> migrate_chain(Json input, const Json& chain, int from_version, int to_version) {
  if (!input.is_object() && !input.is_array()) {
    return Error("document must be object or array");
  }
  auto plan_r = plan_chain(chain, from_version, to_version);
  if (plan_r.isError()) {
    return Error(plan_r.error().message);
  }
  std::vector<const Json*> plan = std::move(plan_r).value();
  Json working = std::move(input);
  for (const Json* migration : plan) {
    auto step = apply_migration_doc(working, *migration);
    if (step.isError()) {
      return Error(step.error().message);
    }
    working = std::move(step).value();
  }
  return Ok(std::move(working));
}

inline Result<Json> migrate_chain_atomic(const Json& input, const Json& chain, int from_version,
                                         int to_version) {
  return migrate_chain(Json(input), chain, from_version, to_version);
}

}  // namespace json_migrate