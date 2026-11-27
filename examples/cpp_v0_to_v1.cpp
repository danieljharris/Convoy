#include <json_migrate/json_migrate.hpp>

#include <iostream>
#include <result/result.hpp>

using json_migrate::Json;
using json_migrate::MigrationEngine;
using result::Result;
#if RESULT_TRY_EXPRESSION
using result::TRY;
#else
using result::TRY_ASSIGN;
#endif

Result<void> run_example() {
  const Json migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "description": "Replace deviceMode/authenticationMode with passthrough",
      "ops": [
        {
          "op": "derive_enum",
          "inputs": {
            "deviceMode": "/config/deviceMode",
            "authenticationMode": "/config/authenticationMode"
          },
          "output": "/config/passthrough",
          "mapping": [
            {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"}
          ],
          "default": "none"
        },
        {"op": "remove", "path": "/config/deviceMode"},
        {"op": "remove", "path": "/config/authenticationMode"}
      ]
    }
  ])");

  Json input{{"version", 0},
             {"config", Json{{"deviceMode", "basic"}, {"authenticationMode", "cardOnly"}}}};
  const Json snapshot = input;
  MigrationEngine engine;

#if RESULT_TRY_EXPRESSION
  Json output = TRY(engine.migrateAtomic(input, migrations, 0, 1));
#else
  Json output{};
  TRY_ASSIGN(output, engine.migrateAtomic(input, migrations, 0, 1));
#endif

  std::cout << output.dump(2) << '\n';
  if (input != snapshot) {
    return result::Error("input was mutated");
  }
  return {};
}

int main() {
  auto outcome = run_example();
  if (outcome.isError()) {
    std::cerr << outcome.error().message << '\n';
    return 1;
  }
  return 0;
}