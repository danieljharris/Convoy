#include <json_migrate/json_migrate.hpp>

#include <iostream>
#include <result/result.hpp>

using json_migrate::Json;
using result::Result;
using result::TRY;

int main() {
  Json chain = Json::parse(R"({
    "chain_id": "example",
    "migrations": [{
      "id": "example-0-to-1",
      "from_version": 0,
      "to_version": 1,
      "ops": [
        {"op": "rename", "from": "/user_name", "to": "/username"},
        {"op": "derive_enum", "path": "/status", "map": {"active": 1, "inactive": 0}},
        {"op": "set", "path": "/schema_version", "value": 1}
      ]
    }]
  })");

  Json input{{"schema_version", 0}, {"user_name", "ada"}, {"status", "active"}};
  const Json snapshot = input;

#if RESULT_TRY_EXPRESSION
  Json output = TRY(json_migrate::migrate_chain_atomic(input, chain, 0, 1));
#else
  Json output{};
  TRY_ASSIGN(output, json_migrate::migrate_chain_atomic(input, chain, 0, 1));
#endif

  std::cout << output.dump(2) << '\n';
  return input == snapshot ? 0 : 2;
}