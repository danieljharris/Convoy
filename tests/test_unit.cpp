#include <json_migrate/json_migrate.hpp>

#include <iostream>
#include <result/result.hpp>

using json_migrate::Json;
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
  if (!doc.contains("schema_version")) {
    return result::Error("missing schema_version");
  }
  return doc.at("schema_version").get<int>();
};

Result<int> load_version_with_try() {
#if RESULT_TRY_EXPRESSION
  const int version = TRY(parse_version(Json{{"schema_version", 1}}));
  return version;
#else
  int version{};
  TRY_ASSIGN(version, parse_version(Json{{"schema_version", 1}}));
  return version;
#endif
}

}  // namespace

int main() {
  Result<int> version = load_version_with_try();
  if (version.isError()) {
    return 1;
  }
  expect(version.value() == 1, "TRY/TRY_ASSIGN explicit int");

  Json chain = Json::parse(R"({
    "chain_id": "example",
    "migrations": [{
      "id": "m0-1",
      "from_version": 0,
      "to_version": 1,
      "ops": [
        {"op": "set", "path": "/value", "value": 2},
        {"op": "set", "path": "/schema_version", "value": 1}
      ]
    }]
  })");

  Json input{{"schema_version", 0}, {"value", 1}};
  Json snapshot = input;
  auto migrated_r = json_migrate::migrate_chain_atomic(input, chain, 0, 1);
  if (migrated_r.isError()) {
    return 1;
  }
  Json migrated = std::move(migrated_r).value();
  expect(migrated["value"] == 2, "migrate value");
  expect(migrated["schema_version"] == 1, "migrate version");
  expect(input == snapshot, "input untouched on atomic success path copy");

  Json bad = input;
  Json before = bad;
  auto failed = json_migrate::migrate_chain_atomic(bad, chain, 0, 2);
  expect(failed.isError(), "missing hop should error");
  expect(bad == before, "input untouched on failure");

  auto validated = json_migrate::validate_chain(chain);
  expect(!validated.isError(), "validate chain");

  const Json shadow_op = Json::parse(R"({
    "op": "derive_enum",
    "inputs": {"deviceMode": "/deviceMode"},
    "output": "/authMethod",
    "mapping": [
      {"when": {"deviceMode": "basic"}, "value": "passthrough"},
      {"when": {"deviceMode": "basic"}, "value": "card"}
    ]
  })");
  auto dup_when = json_migrate::validate_derive_enum_op(shadow_op, nullptr);
  expect(dup_when.isError(), "duplicate when rejected");

  const Json shadow_chain = Json::parse(R"({
    "chain_id": "shadow",
    "migrations": [{
      "id": "s",
      "from_version": 0,
      "to_version": 1,
      "ops": [{
        "op": "derive_enum",
        "inputs": {"deviceMode": "/deviceMode", "authenticationMode": "/authenticationMode"},
        "output": "/authMethod",
        "mapping": [
          {"when": {"deviceMode": "basic"}, "value": "passthrough"},
          {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"}
        ]
      }]
    }]
  })");
  auto warns_r = json_migrate::validate_chain_with_warnings(shadow_chain);
  expect(!warns_r.isError(), "shadow chain validates");
  if (!warns_r.isError()) {
    expect(!warns_r.value().empty(), "shadowing warning emitted");
  }

  if (failures != 0) {
    return 1;
  }
  std::cout << "test_unit: " << 6 << " checks ok\n";
  return 0;
}