#pragma once

#include "error.hpp"
#include "pointer.hpp"

#include <result/result.hpp>

using result::Error;
using result::Ok;
using result::Result;

#include <map>
#include <string>
#include <vector>

namespace json_migrate {

struct DeriveEnumMappingEntry {
  Json when;
  Json value;
};

inline bool derive_enum_when_shadows(const Json& earlier_when, const Json& later_when) {
  if (!earlier_when.is_object() || !later_when.is_object()) {
    return false;
  }
  for (auto it = earlier_when.begin(); it != earlier_when.end(); ++it) {
    if (!later_when.contains(it.key()) || later_when.at(it.key()) != it.value()) {
      return false;
    }
  }
  return true;
}

inline Result<std::vector<DeriveEnumMappingEntry>> parse_derive_enum_mapping(const Json& op) {
  if (!op.contains("mapping") || !op.at("mapping").is_array()) {
    return Error("derive_enum.mapping must be an array");
  }
  std::vector<DeriveEnumMappingEntry> entries;
  for (const auto& item : op.at("mapping")) {
    if (!item.is_object()) {
      return Error("derive_enum mapping entry must be an object");
    }
    if (!item.contains("when") || !item.contains("value")) {
      return Error("derive_enum mapping entry must contain when and value");
    }
    if (!item.at("when").is_object()) {
      return Error("derive_enum mapping when must be an object");
    }
    entries.push_back(DeriveEnumMappingEntry{item.at("when"), item.at("value")});
  }
  if (entries.empty()) {
    return Error("derive_enum.mapping must not be empty");
  }
  return Ok(std::move(entries));
}

inline bool derive_enum_when_matches(const Json& when, const Json& input_values) {
  if (!when.is_object()) {
    return false;
  }
  for (auto it = when.begin(); it != when.end(); ++it) {
    if (!input_values.contains(it.key())) {
      return false;
    }
    if (input_values.at(it.key()) != it.value()) {
      return false;
    }
  }
  return true;
}

inline Result<Json> read_derive_enum_inputs(const Json& doc, const Json& op) {
  if (!op.contains("inputs") || !op.at("inputs").is_object()) {
    return Error("derive_enum.inputs must be an object");
  }
  Json values = Json::object();
  for (auto it = op.at("inputs").begin(); it != op.at("inputs").end(); ++it) {
    if (!it.value().is_string()) {
      return Error("derive_enum input pointer must be a string");
    }
    const std::string ptr = it.value().get<std::string>();
    auto got = pointer::get_value(doc, ptr);
    if (got.isError()) {
      return Error(got.error().message);
    }
    values[it.key()] = got.value();
  }
  return Ok(std::move(values));
}

inline Result<void> validate_derive_enum_op(const Json& op, std::vector<std::string>* warnings) {
  if (!op.contains("inputs") || !op.at("inputs").is_object()) {
    return Error("derive_enum missing inputs object");
  }
  if (!op.contains("output") || !op.at("output").is_string()) {
    return Error("derive_enum missing output pointer");
  }
  const Json& inputs = op.at("inputs");

  auto entries_r = parse_derive_enum_mapping(op);
  if (entries_r.isError()) {
    return Error(entries_r.error().message);
  }
  const std::vector<DeriveEnumMappingEntry>& entries = entries_r.value();

  std::map<Json, size_t> when_to_index;
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& entry = entries[i];
    for (auto w = entry.when.begin(); w != entry.when.end(); ++w) {
      if (!inputs.contains(w.key())) {
        return Error("derive_enum when key '" + w.key() + "' is not in inputs");
      }
    }
    const auto when_it = when_to_index.find(entry.when);
    if (when_it != when_to_index.end()) {
      return Error("derive_enum duplicate when clause (indices " + std::to_string(when_it->second) +
                   " and " + std::to_string(i) + ")");
    }
    when_to_index[entry.when] = i;
  }

  if (warnings != nullptr) {
    for (size_t i = 0; i < entries.size(); ++i) {
      for (size_t j = i + 1; j < entries.size(); ++j) {
        if (derive_enum_when_shadows(entries[i].when, entries[j].when)) {
          warnings->push_back("derive_enum: mapping entry " + std::to_string(j) +
                              " is shadowed by entry " + std::to_string(i));
        }
      }
    }
  }
  return Ok();
}

inline std::vector<std::string> derive_enum_validation_warnings(const Json& op) {
  std::vector<std::string> warnings;
  (void)validate_derive_enum_op(op, &warnings);
  return warnings;
}

inline MigrateResult<void> apply_derive_enum(Json& doc, const Json& op) {
  const std::string output = op.at("output").get<std::string>();
  auto validated = validate_derive_enum_op(op, nullptr);
  if (validated.isError()) {
    return migrate_fail<void>(validated.error().message, "derive_enum", output);
  }
  auto inputs_r = read_derive_enum_inputs(doc, op);
  if (inputs_r.isError()) {
    return migrate_fail<void>(inputs_r.error().message, "derive_enum", output);
  }
  const Json& input_values = inputs_r.value();

  auto entries_r = parse_derive_enum_mapping(op);
  if (entries_r.isError()) {
    return migrate_fail<void>(entries_r.error().message, "derive_enum", output);
  }
  const std::vector<DeriveEnumMappingEntry>& entries = entries_r.value();

  for (const auto& entry : entries) {
    if (derive_enum_when_matches(entry.when, input_values)) {
      return pointer::set_at(doc, output, entry.value);
    }
  }
  if (op.contains("default")) {
    return pointer::set_at(doc, output, op.at("default"));
  }
  return migrate_fail<void>("derive_enum: no matching rule and no default", "derive_enum", output);
}

}  // namespace json_migrate