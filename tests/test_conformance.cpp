#include <json_migrate/json_migrate.hpp>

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