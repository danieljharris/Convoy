#pragma once

#include "error.hpp"

#include <functional>
#include <string>
#include <unordered_map>

namespace json_migrate {

using CustomOpFn = std::function<MigrateResult<void>(Json& doc, const Json& op)>;

inline std::unordered_map<std::string, CustomOpFn>& custom_op_registry() {
  static std::unordered_map<std::string, CustomOpFn> registry;
  return registry;
}

inline void registerHandler(std::string handler, CustomOpFn fn) {
  custom_op_registry().emplace(std::move(handler), std::move(fn));
}

inline void register_custom_op(std::string name, CustomOpFn fn) {
  registerHandler(std::move(name), std::move(fn));
}

inline void clear_custom_ops() { custom_op_registry().clear(); }

}  // namespace json_migrate