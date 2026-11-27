#pragma once

#include "apply.hpp"
#include "chain.hpp"
#include "validate.hpp"

namespace json_migrate {

class MigrationEngine {
 public:
  explicit MigrationEngine(std::string version_path = "/version") : version_path_(std::move(version_path)) {}

  [[nodiscard]] const std::string& version_path() const { return version_path_; }

  void registerHandler(std::string handler, CustomOpFn fn) {
    json_migrate::registerHandler(std::move(handler), std::move(fn));
  }

  Result<void> validate(const Json& migrations) const {
    (void)this;
    return validate_migrations(migrations);
  }

  Result<Json> migrate(Json input, const Json& migrations, int from_version, int to_version) {
    if (!input.is_object() && !input.is_array()) {
      return Error("document must be object or array");
    }
    auto validated = validate(migrations);
    if (validated.isError()) {
      return Error(validated.error().message);
    }
    auto plan_r = plan_chain(migrations, from_version, to_version);
    if (plan_r.isError()) {
      return Error(plan_r.error().message);
    }
    std::vector<const Json*> plan = std::move(plan_r).value();
    Json working = std::move(input);
    for (const Json* migration : plan) {
      auto step = apply_migration_ops(working, *migration);
      if (step.isError()) {
        return Error(step.error().message);
      }
      working = std::move(step).value();
      const int next = migration->at("toVersion").get<int>();
      auto bumped = bump_document_version(working, version_path_, next);
      if (bumped.isError()) {
        return Error(bumped.error().message);
      }
    }
    return Ok(std::move(working));
  }

  Result<Json> migrateAtomic(const Json& input, const Json& migrations, int from_version, int to_version) {
    return migrate(Json(input), migrations, from_version, to_version);
  }

 private:
  std::string version_path_;
};

inline Result<Json> migrate_chain(Json input, const Json& migrations, int from_version, int to_version) {
  MigrationEngine engine;
  return engine.migrate(std::move(input), migrations, from_version, to_version);
}

inline Result<Json> migrate_chain_atomic(const Json& input, const Json& migrations, int from_version,
                                         int to_version) {
  MigrationEngine engine;
  return engine.migrateAtomic(input, migrations, from_version, to_version);
}

}  // namespace json_migrate