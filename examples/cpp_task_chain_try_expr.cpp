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
  Json step_0 = TRY(read_json(migrations_dir / "task-0-to-1.json"));
  Json step_1 = TRY(read_json(migrations_dir / "task-1-to-2.json"));
  return merge_migration_steps({std::move(step_0), std::move(step_1)});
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

Result<void> run_example() {
  const fs::path migrations_dir = fs::path(__FILE__).parent_path() / "migrations";
  Json catalog = TRY(load_steps_from_dir(migrations_dir));
  Json input{{"version", 0},
             {"id", "task-1"},
             {"title", "Ship release"},
             {"legacyPriority", "urgent"},
             {"contextHint", "customer"},
             {"openCount", 3},
             {"workspace", Json::object()},
             {"extras", Json{{"note~draft", true}}}};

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

int main() {
#if defined(CONVOY_EXAMPLE_SPDLOG)
  result::install_spdlog_status_sink();
#endif
  Result<void> outcome = run_example();
  if (outcome.isError()) {
    std::cerr << outcome.error().message << '\n';
    return 1;
  }
  return 0;
}