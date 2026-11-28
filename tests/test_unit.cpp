#include <json_migrate.hpp>

#include <iostream>
#include <result/result.hpp>

using json_migrate::Json;
using json_migrate::MigrationEngine;
using result::Ok;
using result::Result;

namespace {

int failures = 0;

void expect(bool cond, const char* label) {
  if (!cond) {
    std::cerr << "FAIL: " << label << '\n';
    ++failures;
  }
}

auto parse_version = [](const Json& doc) -> Result<int> {
  if (!doc.contains("version")) {
    return result::Error("missing version");
  }
  return doc.at("version").get<int>();
};

Result<int> load_version_with_try() {
  int version{};
  TRY_ASSIGN(version, parse_version(Json{{"version", 1}}));
  return Ok(version);
}

}  // namespace

int main() {
  Result<int> version = load_version_with_try();
  if (version.isError()) {
    return 1;
  }
  expect(version.value() == 1, "TRY_ASSIGN explicit int");

  const Json migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "ops": [
        {"op": "set", "path": "/value", "value": 2}
      ]
    }
  ])");

  MigrationEngine engine;
  Json input{{"version", 0}, {"value", 1}};
  Json snapshot = input;
  json_migrate::MigrateOptions up_to_one{.to_version = 1};
  auto migrated_r = engine.migrateAtomic(input, migrations, up_to_one);
  if (migrated_r.isError()) {
    std::cerr << migrated_r.error().message << '\n';
    return 1;
  }
  Json migrated = std::move(migrated_r).value();
  expect(migrated["value"] == 2, "migrate value");
  expect(migrated["version"] == 1, "engine bumps version");
  expect(input == snapshot, "input untouched on atomic success path copy");

  Json bad = input;
  Json before = bad;
  json_migrate::MigrateOptions up_to_two{.to_version = 2};
  auto failed = engine.migrateAtomic(bad, migrations, up_to_two);
  expect(failed.isError(), "missing hop should error");
  expect(bad == before, "input untouched on failure");

  auto validated = engine.validate(migrations);
  expect(!validated.isError(), "validate migrations");

  const Json shadow_op = Json::parse(R"({
    "op": "derive_enum",
    "inputs": {"legacyTheme": "/legacyTheme"},
    "output": "/themePreset",
    "mapping": [
      {"when": {"legacyTheme": "standard"}, "value": "default"},
      {"when": {"legacyTheme": "standard"}, "value": "sunrise"}
    ]
  })");
  auto dup_when = json_migrate::validate_derive_enum_op(shadow_op, nullptr);
  expect(dup_when.isError(), "duplicate when rejected");

  const Json shadow_migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "ops": [{
        "op": "derive_enum",
        "inputs": {"legacyTheme": "/legacyTheme", "accentHint": "/accentHint"},
        "output": "/themePreset",
        "mapping": [
          {"when": {"legacyTheme": "standard"}, "value": "default"},
          {"when": {"legacyTheme": "standard", "accentHint": "warm"}, "value": "sunrise"}
        ]
      }]
    }
  ])");
  auto warns_r = json_migrate::validate_migrations_with_warnings(shadow_migrations);
  expect(!warns_r.isError(), "shadow migrations validate");
  if (!warns_r.isError()) {
    expect(!warns_r.value().empty(), "shadowing warning emitted");
  }

  if (failures != 0) {
    return 1;
  }
  std::cout << "test_unit: 10 checks ok\n";
  return 0;
}