#include <json_migrate.hpp>

#include <iostream>

int main() {
  nlohmann::json input = {{"version", 0}, {"id", "x"}};
  nlohmann::json migrations = nlohmann::json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "ops": [
        {"op": "set", "path": "/id", "value": "y"}
      ]
    }
  ])");
  json_migrate::MigrationEngine engine;
  json_migrate::MigrateOptions opts{.to_version = 1};
  auto out = engine.migrateAtomic(input, migrations, opts);
  if (out.isError()) {
    return 1;
  }
  std::cout << out.value().dump() << '\n';
  return out.value()["version"].get<int>() == 1 ? 0 : 2;
}