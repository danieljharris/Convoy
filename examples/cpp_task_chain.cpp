#include <json_migrate.hpp>


#include <filesystem>
#include <fstream>
#include <iostream>
#include <result/result.hpp>
#include <sstream>

#if defined(CONVOY_EXAMPLE_SPDLOG)
#include <result/spdlog.hpp>
#endif

namespace fs = std::filesystem;

using json_migrate::Json;
using json_migrate::MigrationEngine;
using json_migrate::MigrateOptions;
using json_migrate::merge_migration_steps;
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

static Result<Json> load_steps_from_dir(const fs::path& migrations_dir) {
  Json step_0;
  Json step_1;
  TRY_ASSIGN(step_0, read_json(migrations_dir / "task-0-to-1.json"));
  TRY_ASSIGN(step_1, read_json(migrations_dir / "task-1-to-2.json"));
  return merge_migration_steps({std::move(step_0), std::move(step_1)});
}

static Result<Json> load_steps_from_catalog_file(const fs::path& path) {
  Json catalog;
  TRY_ASSIGN(catalog, read_json(path));
  return json_migrate::migrations_steps_array(catalog);
}

json_migrate::Result<void> example_inc(Json& doc, const Json& op) {
  if (!op.contains("args") || !op.at("args").is_object()) {
    return json_migrate::migrate_error<void>("example_inc missing args", "custom");
  }
  const std::string path = op.at("args").at("path").get<std::string>();
  auto current = json_migrate::pointer::get_value(doc, path);
  if (current.isError()) {
    return json_migrate::migrate_error<void>(current.error().message);
  }
  if (!current.value().is_number_integer()) {
    return json_migrate::migrate_error<void>("example_inc: integer required", "custom", path);
  }
  const int next = current.value().get<int>() + 1;
  return json_migrate::pointer::set_at(doc, path, next);
}

static Result<Json> sample_input_v0() {
  return Ok(Json{{"version", 0},
                 {"id", "task-1"},
                 {"title", "Ship release"},
                 {"legacyPriority", "urgent"},
                 {"contextHint", "customer"},
                 {"openCount", 3},
                 {"workspace", Json::object()},
                 {"extras", Json{{"note~draft", true}}}});
}

Result<void> run_multi_file_example() {
  const fs::path migrations_dir = fs::path(__FILE__).parent_path() / "migrations";
  Json catalog;
  TRY_ASSIGN(catalog, load_steps_from_dir(migrations_dir));
  Json input;
  TRY_ASSIGN(input, sample_input_v0());

  const Json snapshot = input;
  MigrationEngine engine;
  engine.registerHandler("conformance_inc", example_inc);

  Json output = TRY(engine.migrateAtomic(input, catalog, MigrateOptions{}));
  std::cout << output.dump(2) << '\n';
  if (input != snapshot) {
    return result::Error("input was mutated");
  }
  (void)output;
  return Ok();
}

Result<void> run_catalog_file_example() {
  const fs::path catalog_path = fs::path(__FILE__).parent_path() / "migrations" / "task-chain.json";
  Json catalog;
  TRY_ASSIGN(catalog, load_steps_from_catalog_file(catalog_path));
  Json input;
  TRY_ASSIGN(input, sample_input_v0());

  MigrationEngine engine;
  engine.registerHandler("conformance_inc", example_inc);
  Json output = TRY(engine.migrateAtomic(input, catalog, MigrateOptions{}));
  std::cout << output.dump(2) << '\n';
  (void)output;
  return Ok();
}

int main(int argc, char** argv) {
#if defined(CONVOY_EXAMPLE_SPDLOG)
  result::install_spdlog_status_sink();
#endif
  Result<void> outcome = Ok();
  if (argc > 1 && std::string(argv[1]) == "--catalog") {
    outcome = run_catalog_file_example();
  } else {
    outcome = run_multi_file_example();
  }
  if (outcome.isError()) {
    std::cerr << outcome.error().message << '\n';
    return 1;
  }
  return 0;
}