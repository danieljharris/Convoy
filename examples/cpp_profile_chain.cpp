#include <json_migrate/json_migrate.hpp>
#include <json_migrate/pointer.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <result/result.hpp>
#include <sstream>

namespace fs = std::filesystem;

using json_migrate::Json;
using json_migrate::MigrationEngine;
using result::Ok;
using result::Result;

static Result<Json> read_json(const fs::path& path) {
  std::ifstream in(path);
  if (!in) {
    return result::Error("failed to open " + path.string());
  }
  std::stringstream buffer;
  buffer << in.rdbuf();
  return Json::parse(buffer.str());
}

static Result<Json> load_migration_chain(const fs::path& migrations_dir) {
  Json step_1;
  Json step_2;
  TRY_ASSIGN(step_1, read_json(migrations_dir / "profile-1-to-2.json"));
  TRY_ASSIGN(step_2, read_json(migrations_dir / "profile-2-to-3.json"));
  return Ok(Json::array({std::move(step_1), std::move(step_2)}));
}

json_migrate::MigrateResult<void> example_inc(Json& doc, const Json& op) {
  if (!op.contains("args") || !op.at("args").is_object()) {
    return json_migrate::migrate_fail<void>("example_inc missing args", "custom");
  }
  const std::string path = op.at("args").at("path").get<std::string>();
  auto current = json_migrate::pointer::get_value(doc, path);
  if (current.isError()) {
    return json_migrate::migrate_fail<void>(current.error());
  }
  if (!current.value().is_number_integer()) {
    return json_migrate::migrate_fail<void>("example_inc: integer required", "custom", path);
  }
  const int next = current.value().get<int>() + 1;
  return json_migrate::pointer::set_at(doc, path, next);
}

Result<void> run_example() {
  const fs::path migrations_dir = fs::path(__FILE__).parent_path() / "migrations";
  Json migrations;
  TRY_ASSIGN(migrations, load_migration_chain(migrations_dir));

  Json input{
      {"version", 1},
      {"profile",
       Json{{"displayName", "Alex"},
            {"legacyTheme", "standard"},
            {"accentHint", "warm"},
            {"visitCount", 4}}},
      {"prefs", Json::object()},
      {"extras", Json{{"note~draft", true}}}};

  const Json snapshot = input;
  MigrationEngine engine;
  engine.registerHandler("conformance_inc", example_inc);

  Json output;
  TRY_ASSIGN(output, engine.migrateAtomic(input, migrations, 1, 3));

  std::cout << output.dump(2) << '\n';
  if (input != snapshot) {
    return result::Error("input was mutated");
  }
  return Ok();
}

int main() {
  Result<void> outcome = run_example();
  if (outcome.isError()) {
    std::cerr << outcome.error().message << '\n';
    return 1;
  }
  return 0;
}