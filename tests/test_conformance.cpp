#include <json_migrate/json_migrate.hpp>
#include <json_migrate/pointer.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

using json_migrate::Json;

namespace {

int failures = 0;

Json read_json(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return Json::parse(buffer.str());
}

void register_conformance_custom_ops() {
  json_migrate::register_custom_op("conformance_inc", [](Json& doc, const Json& op) -> json_migrate::MigrateResult<void> {
    if (!op.contains("args") || !op.at("args").is_object()) {
      return json_migrate::migrate_fail<void>("conformance_inc missing args", "custom");
    }
    const std::string path = op.at("args").at("path").get<std::string>();
    auto current = json_migrate::pointer::get_value(doc, path);
    if (current.isError()) {
      return json_migrate::migrate_fail<void>(current.error());
    }
    if (!current.value().is_number_integer()) {
      return json_migrate::migrate_fail<void>("conformance_inc: integer required", "custom", path);
    }
    const int next = current.value().get<int>() + 1;
    return json_migrate::pointer::set_at(doc, path, next);
  });
}

void check_case(const fs::path& path) {
  const Json test = read_json(path);
  Json input = test.at("input");
  const Json& chain = test.at("chain");
  const int from_v = test.at("from_version").get<int>();
  const int to_v = test.at("to_version").get<int>();
  const bool expect_error = test.value("expect_error", false);
  const Json before = input;
  auto outcome = json_migrate::migrate_chain_atomic(input, chain, from_v, to_v);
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
  register_conformance_custom_ops();
  const fs::path cases_dir = fs::path(JSON_MIGRATE_CONFORMANCE_DIR);
  int count = 0;
  for (const auto& entry : fs::directory_iterator(cases_dir)) {
    if (entry.path().extension() != ".json") {
      continue;
    }
    check_case(entry.path());
    ++count;
  }
  if (failures != 0) {
    return 1;
  }
  std::cout << "test_conformance: " << count << " cases ok\n";
  return 0;
}