#include <json_migrate/json_migrate.hpp>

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
  auto out = engine.migrateAtomic(input, migrations, 0, 1);
  if (out.isError()) {
    return 1;
  }
  std::cout << out.value().dump() << '\n';
  return out.value()["version"].get<int>() == 1 ? 0 : 2;
}