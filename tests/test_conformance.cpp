#include <convoy.hpp>


#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

using convoy::Json;
using convoy::MigrationEngine;
using convoy::MigrateOptions;
using convoy::merge_migration_steps;

namespace {

int failures = 0;

Json read_json(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return Json::parse(buffer.str());
}

void register_conformance_custom_ops(MigrationEngine& engine) {
  engine.registerHandler("conformance_inc", [](Json& doc, const Json& op) -> convoy::Result<void> {
    if (!op.contains("args") || !op.at("args").is_object()) {
      return convoy::migrate_error<void>("conformance_inc missing args", "custom");
    }
    const std::string path = op.at("args").at("path").get<std::string>();
    auto current = convoy::pointer::get_value(doc, path);
    if (current.isError()) {
      return convoy::migrate_error<void>(current.error().message);
    }
    if (!current.value().is_number_integer()) {
      return convoy::migrate_error<void>("conformance_inc: integer required", "custom", path);
    }
    const int next = current.value().get<int>() + 1;
    return convoy::pointer::set_at(doc, path, next);
  });
}

void check_case(const fs::path& path, const fs::path& repo_root) {
  const Json test = read_json(path);
  const bool expect_error = test.value("expect_error", false);
  const bool validate_only = test.value("validate_only", false);

  MigrationEngine engine = test.contains("version_path")
                               ? MigrationEngine(test.at("version_path").get<std::string>())
                               : MigrationEngine{};
  register_conformance_custom_ops(engine);

  Json catalog;
  try {
    if (test.contains("migrationFiles")) {
      std::vector<Json> steps;
      for (const auto& rel : test.at("migrationFiles")) {
        steps.push_back(read_json(repo_root / rel.get<std::string>()));
      }
      auto merged = merge_migration_steps(std::move(steps));
      if (merged.isError()) {
        std::cerr << merged.error().message << '\n';
        ++failures;
        return;
      }
      catalog = merged.value();
    } else {
      catalog = test.at("migrations");
    }
  } catch (const std::exception& ex) {
    std::cerr << path << ": " << ex.what() << '\n';
    ++failures;
    return;
  }

  if (validate_only) {
    auto validated = engine.validate(catalog);
    if (expect_error && !validated.isError()) {
      std::cerr << "expected validation error: " << path << '\n';
      ++failures;
    }
    if (!expect_error && validated.isError()) {
      std::cerr << "unexpected validation error: " << path << ": " << validated.error().message << '\n';
      ++failures;
    }
    return;
  }

  if (!test.contains("input")) {
    return;
  }

  Json input = test.at("input");
  const Json before = input;
  MigrateOptions opts;
  if (test.contains("toVersion")) {
    opts.to_version = test.at("toVersion").get<int>();
  }
  if (test.contains("toVersionString")) {
    opts.to_version_string = test.at("toVersionString").get<std::string>();
  }
  if (test.contains("fromVersionOverride")) {
    opts.from_version = test.at("fromVersionOverride").get<int>();
  }
  if (test.contains("fromVersionStringOverride")) {
    opts.from_version_string = test.at("fromVersionStringOverride").get<std::string>();
  }

  auto outcome = engine.migrateAtomic(input, catalog, opts);
  if (expect_error) {
    if (!outcome.isError()) {
      std::cerr << "expected error: " << path << '\n';
      ++failures;
      return;
    }
    if (input != before) {
      std::cerr << "input mutated on failure: " << path << '\n';
      ++failures;
    }
    if (test.contains("expected") && input != test.at("expected")) {
      std::cerr << "input drift on failure: " << path << '\n';
      ++failures;
    }
    return;
  }
  if (outcome.isError()) {
    std::cerr << "unexpected error in " << path << ": " << outcome.error().message << '\n';
    ++failures;
    return;
  }
  if (outcome.value() != test.at("expected")) {
    std::cerr << "output mismatch: " << path << '\n';
    std::cerr << " got: " << outcome.value().dump(2) << '\n';
    std::cerr << " want:" << test.at("expected").dump(2) << '\n';
    ++failures;
  }
}

}  // namespace

int main() {
  const fs::path cases_dir = fs::path(CONVOY_CONFORMANCE_DIR);
  const fs::path repo_root = fs::path(CONVOY_REPO_ROOT);
  int count = 0;
  for (const auto& entry : fs::directory_iterator(cases_dir)) {
    if (entry.path().extension() != ".json") {
      continue;
    }
    check_case(entry.path(), repo_root);
    ++count;
  }
  if (failures != 0) {
    return 1;
  }
  std::cout << "test_conformance: " << count << " cases ok\n";
  return 0;
}