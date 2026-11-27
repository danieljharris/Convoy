#include <json_migrate/json_migrate.hpp>

#include <iostream>

int main() {
  nlohmann::json input = {{"schema_version", 0}, {"id", "x"}};
  nlohmann::json chain = nlohmann::json::parse(R"({
    "chain_id": "smoke",
    "migrations": [{
      "id": "s0-1",
      "from_version": 0,
      "to_version": 1,
      "ops": [
        {"op": "set", "path": "/schema_version", "value": 1}
      ]
    }]
  })");
  auto out = json_migrate::migrate_chain_atomic(input, chain, 0, 1);
  if (out.isError()) {
    return 1;
  }
  std::cout << out.value().dump() << '\n';
  return 0;
}