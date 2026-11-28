#include <convoy.hpp>

#include <iostream>
#include <result/result.hpp>

using convoy::Json;
using convoy::MigrationEngine;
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
  convoy::MigrateOptions up_to_one{.to_version = 1};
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
  convoy::MigrateOptions up_to_two{.to_version = 2};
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
  auto dup_when = convoy::validate_derive_enum_op(shadow_op, nullptr);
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
  auto warns_r = convoy::validate_migrations_with_warnings(shadow_migrations);
  expect(!warns_r.isError(), "shadow migrations validate");
  if (!warns_r.isError()) {
    expect(!warns_r.value().empty(), "shadowing warning emitted");
  }

  auto semver_short = convoy::version::parse_semver_string("1.2");
  expect(!semver_short.isError() && semver_short.value().minor == 2 && semver_short.value().patch == 0,
         "bare 1.2 is 1.2.0");
  auto semver_pre_a = convoy::version::parse_semver_string("1.0.0-alpha");
  auto semver_rel = convoy::version::parse_semver_string("1.0.0");
  expect(!semver_pre_a.isError() && !semver_rel.isError(),
         "semver parse pre and release");
  convoy::Version v_pre;
  v_pre.repr = convoy::version::Repr::Semver;
  v_pre.semver = semver_pre_a.value();
  convoy::Version v_rel;
  v_rel.repr = convoy::version::Repr::Semver;
  v_rel.semver = semver_rel.value();
  expect(v_pre.compare(v_rel) < 0, "prerelease below release");

  const Json semver_migrations = Json::parse(R"([
    {"fromVersion": "1.2.0", "toVersion": "1.2.1", "ops": [{"op": "set", "path": "/k", "value": 1}]},
    {"fromVersion": "1.2.1", "toVersion": "1.3.0", "ops": [{"op": "set", "path": "/k", "value": 2}]}
  ])");
  Json semver_input{{"version", "1.2.0"}};
  auto semver_out = engine.migrateAtomic(semver_input, semver_migrations, convoy::MigrateOptions{});
  expect(!semver_out.isError(), "semver chain migrate");
  if (!semver_out.isError()) {
    expect(semver_out.value()["version"] == "1.3.0", "semver bump string version");
    expect(semver_out.value()["k"] == 2, "semver chain applies ops");
  }

  const Json mixed = Json::parse(R"([
    {"fromVersion": 0, "toVersion": "1.0.0", "ops": []}
  ])");
  expect(engine.validate(mixed).isError(), "reject mixed int/semver chain");

  if (failures != 0) {
    return 1;
  }
  std::cout << "test_unit: 16 checks ok\n";
  return 0;
}