#pragma once

#include <nlohmann/json.hpp>
#include <result/result.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace convoy {

using Json = nlohmann::json;
using result::Error;
using result::Ok;
using result::Result;
using result::Warn;

template <typename T>
inline Result<T> migrate_error(std::string message, std::string op = {}, std::string pointer = {}) {
  if (!op.empty()) message += " (op=" + op + ")";
  if (!pointer.empty()) message += " at " + pointer;
  return Error(std::move(message));
}

namespace pointer {

/// Default JSON Pointer for the document **schema/catalog** version field (`MigrationEngine`).
inline constexpr const char* kDefaultSchemaVersionPointer = "/version";

inline Result<std::string> unescape_token(std::string_view token) {
  std::string out;
  out.reserve(token.size());
  for (std::size_t i = 0; i < token.size(); ++i) {
    if (token[i] != '~') {
      out.push_back(token[i]);
      continue;
    }
    if (i + 1 >= token.size()) {
      return Error("invalid JSON Pointer: incomplete escape");
    }
    if (token[i + 1] == '0') {
      out.push_back('~');
      ++i;
    } else if (token[i + 1] == '1') {
      out.push_back('/');
      ++i;
    } else {
      return Error("invalid JSON Pointer escape: ~" + std::string(1, token[i + 1]));
    }
  }
  return Ok(std::move(out));
}

/// Tokenize an RFC 6901 pointer. Only `""` means the document root (no tokens).
inline Result<std::vector<std::string>> parse_tokens(std::string_view pointer) {
  std::vector<std::string> out;
  if (pointer.empty()) {
    return Ok(std::move(out));
  }
  if (!pointer.starts_with('/')) {
    return Error("JSON Pointer must be empty or start with '/'");
  }
  std::size_t start = 1;
  for (std::size_t i = 1; i <= pointer.size(); ++i) {
    if (i == pointer.size() || pointer[i] == '/') {
      auto raw = pointer.substr(start, i - start);
      auto unescaped = unescape_token(raw);
      if (unescaped.isError()) {
        return Error(unescaped.error().message);
      }
      out.push_back(std::move(unescaped.value()));
      start = i + 1;
    }
  }
  return Ok(std::move(out));
}

[[nodiscard]] inline bool is_document_root_pointer(std::string_view pointer) {
  return pointer.empty();
}

inline Result<std::size_t> parse_index(std::string_view token) {
  std::size_t value = 0;
  const auto* begin = token.data();
  const auto* end = token.data() + token.size();
  const auto [ptr, ec] = std::from_chars(begin, end, value);
  if (ec != std::errc{} || ptr != end) {
    return migrate_error<std::size_t>("invalid array index: " + std::string(token));
  }
  return Result<std::size_t>(value);
}

template <typename T>
inline Result<T> forward_error(const Result<std::size_t>& err) {
  return migrate_error<T>(err.error().message);
}

inline Result<const Json*> resolve_ptr(const Json& doc, std::string_view pointer) {
  auto toks_r = parse_tokens(pointer);
  if (toks_r.isError()) {
    return migrate_error<const Json*>(toks_r.error().message, {}, std::string(pointer));
  }
  const Json* cur = &doc;
  for (const auto& raw : toks_r.value()) {
    if (cur->is_array()) {
      auto idx = parse_index(raw);
      if (idx.isError()) {
        return forward_error<const Json*>(idx);
      }
      if (idx.value() >= cur->size()) {
        return migrate_error<const Json*>("array index out of range", {}, std::string(pointer));
      }
      cur = &(*cur)[idx.value()];
    } else if (cur->is_object()) {
      auto it = cur->find(raw);
      if (it == cur->end()) {
        return migrate_error<const Json*>("key not found: " + raw, {}, std::string(pointer));
      }
      cur = &it.value();
    } else {
      return migrate_error<const Json*>("cannot traverse scalar", {}, std::string(pointer));
    }
  }
  return cur;
}

inline Result<Json*> resolve_mut(Json& doc, std::string_view pointer) {
  auto toks_r = parse_tokens(pointer);
  if (toks_r.isError()) {
    return migrate_error<Json*>(toks_r.error().message, {}, std::string(pointer));
  }
  Json* cur = &doc;
  for (const auto& raw : toks_r.value()) {
    if (cur->is_array()) {
      auto idx = parse_index(raw);
      if (idx.isError()) {
        return forward_error<Json*>(idx);
      }
      if (idx.value() >= cur->size()) {
        return migrate_error<Json*>("array index out of range", {}, std::string(pointer));
      }
      cur = &(*cur)[idx.value()];
    } else if (cur->is_object()) {
      if (!cur->contains(raw)) {
        return migrate_error<Json*>("key not found: " + raw, {}, std::string(pointer));
      }
      cur = &(*cur)[raw];
    } else {
      return migrate_error<Json*>("cannot traverse scalar", {}, std::string(pointer));
    }
  }
  return cur;
}

inline Result<Json> get_value(const Json& doc, std::string_view pointer) {
  auto resolved = resolve_ptr(doc, pointer);
  if (resolved.isError()) {
    return migrate_error<Json>(resolved.error().message);
  }
  return *resolved.value();
}

inline Result<Json*> resolve_parent(Json& doc, std::string_view pointer, std::string& leaf) {
  auto toks_r = parse_tokens(pointer);
  if (toks_r.isError()) {
    return migrate_error<Json*>(toks_r.error().message, {}, std::string(pointer));
  }
  const auto& toks = toks_r.value();
  if (toks.empty()) {
    return migrate_error<Json*>("pointer must name a value", {}, std::string(pointer));
  }
  leaf = toks.back();
  Json* cur = &doc;
  for (std::size_t i = 0; i + 1 < toks.size(); ++i) {
    if (cur->is_array()) {
      auto idx = parse_index(toks[i]);
      if (idx.isError()) {
        return forward_error<Json*>(idx);
      }
      cur = &(*cur)[idx.value()];
    } else if (!cur->is_object()) {
      return migrate_error<Json*>("cannot traverse scalar", {}, std::string(pointer));
    } else if (!cur->contains(toks[i])) {
      return migrate_error<Json*>("key not found: " + toks[i], {}, std::string(pointer));
    } else {
      cur = &(*cur)[toks[i]];
    }
  }
  return cur;
}

inline Result<void> set_at(Json& doc, std::string_view pointer, Json value) {
  if (is_document_root_pointer(pointer)) {
    doc = std::move(value);
    return {};
  }
  auto toks_r = parse_tokens(pointer);
  if (toks_r.isError()) {
    return migrate_error<void>(toks_r.error().message, "set", std::string(pointer));
  }
  std::string leaf;
  auto parent = resolve_parent(doc, pointer, leaf);
  if (parent.isError()) {
    return migrate_error<void>(parent.error().message);
  }
  Json* cur = parent.value();
  if (cur->is_array()) {
    auto idx = parse_index(leaf);
    if (idx.isError()) {
      return migrate_error<void>(idx.error().message);
    }
    if (idx.value() >= cur->size()) {
      return migrate_error<void>("array index out of range", "set", std::string(pointer));
    }
    (*cur)[idx.value()] = std::move(value);
    return {};
  }
  if (!cur->is_object()) {
    return migrate_error<void>("set parent must be object", "set", std::string(pointer));
  }
  (*cur)[leaf] = std::move(value);
  return {};
}

inline Result<void> remove_at(Json& doc, std::string_view pointer) {
  if (is_document_root_pointer(pointer)) {
    return migrate_error<void>("cannot remove root", "remove", std::string(pointer));
  }
  auto toks_r = parse_tokens(pointer);
  if (toks_r.isError()) {
    return migrate_error<void>(toks_r.error().message, "remove", std::string(pointer));
  }
  const auto& toks = toks_r.value();
  if (toks.empty()) {
    return migrate_error<void>("cannot remove root", "remove", std::string(pointer));
  }
  std::string leaf;
  auto parent = resolve_parent(doc, pointer, leaf);
  if (parent.isError()) {
    return migrate_error<void>(parent.error().message);
  }
  Json* cur = parent.value();
  if (cur->is_array()) {
    auto idx = parse_index(leaf);
    if (idx.isError()) {
      return migrate_error<void>(idx.error().message);
    }
    if (idx.value() >= cur->size()) {
      return migrate_error<void>("array index out of range", "remove", std::string(pointer));
    }
    cur->erase(cur->begin() + static_cast<std::ptrdiff_t>(idx.value()));
    return {};
  }
  if (!cur->is_object() || !cur->contains(leaf)) {
    return migrate_error<void>("key not found", "remove", std::string(pointer));
  }
  cur->erase(leaf);
  return {};
}

}  // namespace pointer

using CustomOpFn = std::function<Result<void>(Json& doc, const Json& op)>;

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

inline Result<void> apply_derive_enum(Json& doc, const Json& op) {
  const std::string output = op.at("output").get<std::string>();
  auto validated = validate_derive_enum_op(op, nullptr);
  if (validated.isError()) {
    return migrate_error<void>(validated.error().message, "derive_enum", output);
  }
  auto inputs_r = read_derive_enum_inputs(doc, op);
  if (inputs_r.isError()) {
    return migrate_error<void>(inputs_r.error().message, "derive_enum", output);
  }
  const Json& input_values = inputs_r.value();

  auto entries_r = parse_derive_enum_mapping(op);
  if (entries_r.isError()) {
    return migrate_error<void>(entries_r.error().message, "derive_enum", output);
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
  return migrate_error<void>("derive_enum: no matching rule and no default", "derive_enum", output);
}

inline Result<void> apply_op(Json& doc, const Json& op) {
  if (!op.is_object() || !op.contains("op")) {
    return migrate_error<void>("op object must contain 'op'", "unknown");
  }
  const std::string kind = op.at("op").get<std::string>();

  if (kind == "set") {
    const auto path = op.at("path").get<std::string>();
    return pointer::set_at(doc, path, op.at("value"));
  }
  if (kind == "remove") {
    return pointer::remove_at(doc, op.at("path").get<std::string>());
  }
  if (kind == "copy" || kind == "move") {
    const auto from = op.at("from").get<std::string>();
    const auto to = op.at("to").get<std::string>();
    auto value = pointer::get_value(doc, from);
    if (value.isError()) {
      return migrate_error<void>(value.error().message);
    }
    auto set = pointer::set_at(doc, to, value.value());
    if (set.isError()) {
      return set;
    }
    if (kind == "move") {
      auto removed = pointer::remove_at(doc, from);
      if (removed.isError()) {
        return removed;
      }
    }
    return {};
  }
  if (kind == "rename") {
    const auto from = op.at("from").get<std::string>();
    const auto to = op.at("to").get<std::string>();
    auto value = pointer::get_value(doc, from);
    if (value.isError()) {
      return migrate_error<void>(value.error().message);
    }
    auto set = pointer::set_at(doc, to, std::move(value.value()));
    if (set.isError()) {
      return set;
    }
    return pointer::remove_at(doc, from);
  }
  if (kind == "set_if_absent") {
    const auto path = op.at("path").get<std::string>();
    auto existing = pointer::resolve_ptr(doc, path);
    if (!existing.isError()) {
      return Warn("set_if_absent: path already present");
    }
    return pointer::set_at(doc, path, op.at("value"));
  }
  if (kind == "derive_enum") {
    return apply_derive_enum(doc, op);
  }
  if (kind == "custom") {
    if (!op.contains("handler")) {
      return migrate_error<void>("custom op missing handler", kind);
    }
    const std::string handler = op.at("handler").get<std::string>();
    const auto& registry = custom_op_registry();
    const auto it = registry.find(handler);
    if (it == registry.end()) {
      return migrate_error<void>("unknown custom op handler: " + handler, kind);
    }
    return it->second(doc, op);
  }
  return migrate_error<void>("unknown op: " + kind, kind);
}

inline Result<Json> apply_migration_ops(Json& doc, const Json& migration) {
  if (!migration.is_object()) {
    return Error("migration must be an object");
  }
  if (!migration.contains("ops") || !migration.at("ops").is_array()) {
    return Error("migration.ops must be an array");
  }
  for (const auto& op : migration.at("ops")) {
    auto applied = apply_op(doc, op);
    if (applied.isError()) {
      return Error(applied.error().message);
    }
  }
  return Ok(std::move(doc));
}

namespace version {

enum class Repr { Integer, Semver };

inline bool is_valid_semver_core(std::string_view core) {
  if (core.empty()) {
    return false;
  }
  int dots = 0;
  for (char c : core) {
    if (c == '.') {
      ++dots;
    } else if (!std::isdigit(static_cast<unsigned char>(c))) {
      return false;
    }
  }
  return dots >= 0 && dots <= 2;
}

inline Result<std::vector<std::string>> split_dot(std::string_view s) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  for (std::size_t i = 0; i <= s.size(); ++i) {
    if (i == s.size() || s[i] == '.') {
      if (i == start) {
        return Error("invalid semver segment");
      }
      parts.emplace_back(s.substr(start, i - start));
      start = i + 1;
    }
  }
  return Ok(std::move(parts));
}

inline Result<int> parse_nonneg_int(std::string_view s) {
  if (s.empty()) {
    return Error("semver numeric component must not be empty");
  }
  if (s.size() > 1 && s.front() == '0') {
    return Error("semver numeric component must not have leading zeros");
  }
  int value = 0;
  for (char c : s) {
    if (!std::isdigit(static_cast<unsigned char>(c))) {
      return Error("semver numeric component must be digits");
    }
    value = value * 10 + (c - '0');
  }
  return Ok(value);
}

inline int compare_identifiers(const std::string& a, const std::string& b) {
  const bool a_num = !a.empty() && std::all_of(a.begin(), a.end(),
                                               [](unsigned char c) { return std::isdigit(c); });
  const bool b_num = !b.empty() && std::all_of(b.begin(), b.end(),
                                               [](unsigned char c) { return std::isdigit(c); });
  if (a_num && b_num) {
    auto ai = parse_nonneg_int(a);
    auto bi = parse_nonneg_int(b);
    if (ai.isError() || bi.isError()) {
      return a.compare(b);
    }
    if (ai.value() < bi.value()) {
      return -1;
    }
    if (ai.value() > bi.value()) {
      return 1;
    }
    return 0;
  }
  if (a_num != b_num) {
    return a_num ? -1 : 1;
  }
  return a.compare(b);
}

inline int compare_prerelease(const std::string& a, const std::string& b) {
  if (a.empty() && b.empty()) {
    return 0;
  }
  if (a.empty()) {
    return 1;
  }
  if (b.empty()) {
    return -1;
  }
  const auto split = [](const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= s.size(); ++i) {
      if (i == s.size() || s[i] == '.') {
        out.emplace_back(s.substr(start, i - start));
        start = i + 1;
      }
    }
    return out;
  };
  const auto ap = split(a);
  const auto bp = split(b);
  const std::size_t n = std::max(ap.size(), bp.size());
  for (std::size_t i = 0; i < n; ++i) {
    if (i >= ap.size()) {
      return -1;
    }
    if (i >= bp.size()) {
      return 1;
    }
    const int c = compare_identifiers(ap[i], bp[i]);
    if (c != 0) {
      return c;
    }
  }
  return 0;
}

struct Semver {
  int major = 0;
  int minor = 0;
  int patch = 0;
  std::string prerelease;
  std::string build;
  std::string canonical;
};

inline Result<Semver> parse_semver_string(std::string_view raw) {
  std::string s(raw);
  if (s.empty()) {
    return Error("semver version must not be empty");
  }
  std::string build;
  const std::size_t plus = s.find('+');
  if (plus != std::string::npos) {
    build = s.substr(plus + 1);
    s = s.substr(0, plus);
  }
  std::string prerelease;
  const std::size_t minus = s.find('-');
  if (minus != std::string::npos) {
    prerelease = s.substr(minus + 1);
    s = s.substr(0, minus);
  }
  if (!is_valid_semver_core(s)) {
    return Error("invalid semver version: " + std::string(raw));
  }
  auto parts_r = split_dot(s);
  if (parts_r.isError()) {
    return Error(parts_r.error().message);
  }
  const auto& parts = parts_r.value();
  if (parts.empty() || parts.size() > 3) {
    return Error("invalid semver version: " + std::string(raw));
  }
  auto maj = parse_nonneg_int(parts[0]);
  if (maj.isError()) {
    return Error(maj.error().message);
  }
  int minor = 0;
  int patch = 0;
  if (parts.size() >= 2) {
    auto min_r = parse_nonneg_int(parts[1]);
    if (min_r.isError()) {
      return Error(min_r.error().message);
    }
    minor = min_r.value();
  }
  if (parts.size() >= 3) {
    auto pat_r = parse_nonneg_int(parts[2]);
    if (pat_r.isError()) {
      return Error(pat_r.error().message);
    }
    patch = pat_r.value();
  }
  Semver out{.major = maj.value(), .minor = minor, .patch = patch};
  out.prerelease = prerelease;
  out.build = build;
  out.canonical = std::to_string(out.major) + "." + std::to_string(out.minor) + "." +
                  std::to_string(out.patch);
  if (!prerelease.empty()) {
    out.canonical += "-" + prerelease;
  }
  return Ok(std::move(out));
}

struct Version {
  Repr repr = Repr::Integer;
  int integer = 0;
  Semver semver{};

  static Version from_int(int v) {
    Version out;
    out.repr = Repr::Integer;
    out.integer = v;
    return out;
  }

  static Version semver_zero() {
    Version out;
    out.repr = Repr::Semver;
    out.semver = Semver{.major = 0, .minor = 0, .patch = 0, .canonical = "0.0.0"};
    return out;
  }

  [[nodiscard]] Json to_json() const {
    if (repr == Repr::Integer) {
      return integer;
    }
    return semver.canonical;
  }

  [[nodiscard]] std::string to_string() const {
    if (repr == Repr::Integer) {
      return std::to_string(integer);
    }
    return semver.canonical;
  }

  [[nodiscard]] std::string storage_key() const {
    if (repr == Repr::Integer) {
      return "i:" + std::to_string(integer);
    }
    return "s:" + semver.canonical;
  }

  static Result<Version> from_json_value(const Json& j, Repr expected) {
    if (expected == Repr::Integer) {
      if (!j.is_number_integer()) {
        return Error("document version must be an integer");
      }
      return Ok(from_int(j.get<int>()));
    }
    if (!j.is_string()) {
      return Error("document version must be a semver string");
    }
    auto parsed = parse_semver_string(j.get<std::string>());
    if (parsed.isError()) {
      return Error(parsed.error().message);
    }
    Version out;
    out.repr = Repr::Semver;
    out.semver = std::move(parsed).value();
    return Ok(std::move(out));
  }

  static Result<Version> parse_migration_field(const Json& migration, const char* key) {
    if (!migration.contains(key)) {
      return Error(std::string("migration missing ") + key);
    }
    const Json& v = migration.at(key);
    if (v.is_number_integer()) {
      if (v.get<int>() < 0) {
        return Error(std::string(key) + " must be >= 0");
      }
      return Ok(from_int(v.get<int>()));
    }
    if (v.is_string()) {
      auto sv = parse_semver_string(v.get<std::string>());
      if (sv.isError()) {
        return Error(sv.error().message);
      }
      Version out;
      out.repr = Repr::Semver;
      out.semver = std::move(sv).value();
      return Ok(std::move(out));
    }
    return Error(std::string(key) + " must be an integer or semver string");
  }

  [[nodiscard]] int compare(const Version& other) const {
    if (repr != other.repr) {
      return repr == Repr::Integer ? -2 : 2;
    }
    if (repr == Repr::Integer) {
      if (integer < other.integer) {
        return -1;
      }
      if (integer > other.integer) {
        return 1;
      }
      return 0;
    }
    if (semver.major != other.semver.major) {
      return semver.major < other.semver.major ? -1 : 1;
    }
    if (semver.minor != other.semver.minor) {
      return semver.minor < other.semver.minor ? -1 : 1;
    }
    if (semver.patch != other.semver.patch) {
      return semver.patch < other.semver.patch ? -1 : 1;
    }
    return compare_prerelease(semver.prerelease, other.semver.prerelease);
  }

  [[nodiscard]] bool equal(const Version& other) const { return compare(other) == 0; }
};

enum class ChainKind { Integer, Semver };

inline Result<ChainKind> repr_to_kind(Repr r) {
  if (r == Repr::Integer) {
    return Ok(ChainKind::Integer);
  }
  return Ok(ChainKind::Semver);
}

inline Result<void> assert_same_repr(const Version& a, const Version& b) {
  if (a.repr != b.repr) {
    return Error("mixed integer and semver versions in one chain");
  }
  return Ok();
}

inline Result<ChainKind> migration_chain_kind(const Json& steps) {
  if (!steps.is_array() || steps.empty()) {
    return Ok(ChainKind::Integer);
  }
  std::optional<ChainKind> kind;
  for (const auto& m : steps) {
    for (const char* key : {"fromVersion", "toVersion"}) {
      if (!m.contains(key)) {
        continue;
      }
      const Json& v = m.at(key);
      std::optional<Repr> repr;
      if (v.is_number_integer()) {
        repr = Repr::Integer;
      } else if (v.is_string()) {
        repr = Repr::Semver;
      } else {
        return Error("version fields must be integers or semver strings");
      }
      if (!kind.has_value()) {
        kind = repr_to_kind(*repr).value();
      } else if (*kind != repr_to_kind(*repr).value()) {
        return Error("mixed integer and semver versions in one chain");
      }
    }
  }
  return Ok(kind.value_or(ChainKind::Integer));
}

}  // namespace version

using Version = version::Version;

inline Result<Version> migration_from_version(const Json& migration) {
  return Version::parse_migration_field(migration, "fromVersion");
}

inline Result<Version> migration_to_version(const Json& migration) {
  return Version::parse_migration_field(migration, "toVersion");
}

inline Result<std::vector<Json>> load_migrations(const Json& migrations) {
  if (!migrations.is_array()) {
    return Error("migrations must be a JSON array");
  }
  std::vector<Json> list;
  list.reserve(migrations.size());
  for (const auto& item : migrations) {
    list.push_back(item);
  }
  return Ok(std::move(list));
}

inline Result<std::vector<const Json*>> plan_chain(const Json& migrations, const Version& from_version,
                                                  const Version& to_version) {
  if (!migrations.is_array()) {
    return Error("migrations must be a JSON array");
  }
  if (from_version.equal(to_version)) {
    return Ok(std::vector<const Json*>{});
  }
  if (from_version.compare(to_version) > 0) {
    return Error("downgrades are not supported");
  }
  const Json& arr = migrations;
  std::vector<const Json*> plan;
  Version current = from_version;
  while (current.compare(to_version) < 0) {
    const Json* step = nullptr;
    for (const auto& m : arr) {
      if (!m.contains("fromVersion")) {
        continue;
      }
      auto from_r = migration_from_version(m);
      if (from_r.isError()) {
        return Error(from_r.error().message);
      }
      if (from_r.value().equal(current)) {
        step = &m;
        break;
      }
    }
    if (step == nullptr) {
      return Error("no migration from version " + current.to_string());
    }
    auto to_r = migration_to_version(*step);
    if (to_r.isError()) {
      return Error(to_r.error().message);
    }
    const Version next = to_r.value();
    if (next.compare(current) <= 0) {
      return Error("non-incremental migration " + current.to_string() + " -> " + next.to_string());
    }
    if (from_version.repr != next.repr) {
      return Error("mixed integer and semver versions in one chain");
    }
    plan.push_back(step);
    current = next;
  }
  if (!current.equal(to_version)) {
    return Error("chain does not reach target version " + to_version.to_string());
  }
  return Ok(std::move(plan));
}

inline Result<void> bump_document_version(Json& doc, const std::string& version_path, const Version& to_version) {
  auto set = pointer::set_at(doc, version_path, to_version.to_json());
  if (set.isError()) {
    return Error(set.error().message);
  }
  return Ok();
}

/// Normalize a catalog to a plain JSON array of migration steps.
/// Accepts a step array `[{...}]` or a single step object.
inline Result<Json> migrations_steps_array(const Json& catalog) {
  if (catalog.is_array()) {
    return Ok(catalog);
  }
  if (catalog.is_object()) {
    if (catalog.contains("fromVersion") && catalog.contains("toVersion") && catalog.contains("ops")) {
      return Ok(Json::array({catalog}));
    }
  }
  return Error("migrations must be a JSON array of steps or one step object");
}

inline Result<Json> merge_migration_steps(std::vector<Json> steps) {
  if (steps.empty()) {
    return Ok(Json::array());
  }
  std::sort(steps.begin(), steps.end(), [](const Json& a, const Json& b) {
    const auto av = migration_from_version(a);
    const auto bv = migration_from_version(b);
    if (av.isError() || bv.isError()) {
      return false;
    }
    return av.value().compare(bv.value()) < 0;
  });
  Json merged = Json::array();
  for (const auto& step : steps) {
    auto from_r = migration_from_version(step);
    if (from_r.isError()) {
      return Error(from_r.error().message);
    }
    const Version from_v = from_r.value();
    for (const auto& existing : merged) {
      auto existing_from = migration_from_version(existing);
      if (existing_from.isError()) {
        return Error(existing_from.error().message);
      }
      if (existing_from.value().equal(from_v)) {
        return Error("duplicate migration fromVersion " + from_v.to_string());
      }
    }
    merged.push_back(step);
  }
  return Ok(std::move(merged));
}

/// Document version at `version_path`. Missing pointer → `0` / `0.0.0` per chain kind.
inline Result<Version> read_document_version(const Json& doc, const std::string& version_path,
                                             version::ChainKind kind) {
  auto current = pointer::get_value(doc, version_path);
  if (current.isError()) {
    return Ok(kind == version::ChainKind::Integer ? Version::from_int(0) : Version::semver_zero());
  }
  const version::Repr expected =
      kind == version::ChainKind::Integer ? version::Repr::Integer : version::Repr::Semver;
  return Version::from_json_value(current.value(), expected);
}

inline Result<Version> chain_latest_version(const Json& steps_array) {
  if (!steps_array.is_array() || steps_array.empty()) {
    return Error("migrations chain is empty");
  }
  std::optional<Version> latest;
  for (const auto& m : steps_array) {
    auto to_r = migration_to_version(m);
    if (to_r.isError()) {
      return Error(to_r.error().message);
    }
    const Version& v = to_r.value();
    if (!latest.has_value() || latest->compare(v) < 0) {
      latest = v;
    }
  }
  return Ok(*latest);
}

inline Result<void> validate_migration_shape(const Json& migration) {
  static const char* required[] = {"fromVersion", "toVersion", "ops"};
  for (const char* key : required) {
    if (!migration.contains(key)) {
      return Error(std::string("migration missing '") + key + "'");
    }
  }
  if (!migration.at("ops").is_array()) {
    return Error("migration.ops must be array");
  }
  return Ok();
}

inline Result<void> validate_pointer_syntax(const Json& op, const char* key) {
  if (!op.contains(key)) {
    return Ok();
  }
  if (!op.at(key).is_string()) {
    return Error(std::string("op.") + key + " must be string");
  }
  const std::string ptr = op.at(key).get<std::string>();
  if (pointer::is_document_root_pointer(ptr)) {
    return Ok();
  }
  auto tokens = pointer::parse_tokens(ptr);
  if (tokens.isError()) {
    return Error(tokens.error().message);
  }
  return Ok();
}

inline Result<void> validate_op_shape(const Json& op) {
  if (!op.is_object() || !op.contains("op")) {
    return Error("op must be an object with op");
  }
  const std::string kind = op.at("op").get<std::string>();
  if (kind == "derive_enum") {
    return validate_derive_enum_op(op, nullptr);
  }
  if (kind == "custom" && !op.contains("handler")) {
    return Error("custom op missing handler");
  }
  static const char* pointer_keys[] = {"path", "from", "to"};
  for (const char* key : pointer_keys) {
    auto ptr_v = validate_pointer_syntax(op, key);
    if (ptr_v.isError()) {
      return Error(ptr_v.error().message);
    }
  }
  return Ok();
}

inline Result<std::vector<std::string>> validate_migration(const Json& migration) {
  auto shape = validate_migration_shape(migration);
  if (shape.isError()) {
    return Error(shape.error().message);
  }
  std::vector<std::string> warnings;
  for (const auto& op : migration.at("ops")) {
    auto op_v = validate_op_shape(op);
    if (op_v.isError()) {
      return Error(op_v.error().message);
    }
    if (op.is_object() && op.at("op").get<std::string>() == "derive_enum") {
      auto w = derive_enum_validation_warnings(op);
      warnings.insert(warnings.end(), w.begin(), w.end());
    }
  }
  return Ok(std::move(warnings));
}

inline Result<void> validate_custom_handlers(const Json& migration) {
  for (const auto& op : migration.at("ops")) {
    if (!op.is_object() || op.at("op").get<std::string>() != "custom") {
      continue;
    }
    const std::string handler = op.at("handler").get<std::string>();
    if (custom_op_registry().find(handler) == custom_op_registry().end()) {
      return Error("missing handler: " + handler);
    }
  }
  return Ok();
}

inline Result<void> validate_migrations_structure(const Json& migrations) {
  auto steps_r = migrations_steps_array(migrations);
  if (steps_r.isError()) {
    return Error(steps_r.error().message);
  }
  const Json& steps = steps_r.value();
  auto kind_r = version::migration_chain_kind(steps);
  if (kind_r.isError()) {
    return Error(kind_r.error().message);
  }
  const version::ChainKind kind = kind_r.value();
  std::map<std::string, Version> from_to;
  std::vector<Version> from_versions;
  for (const auto& m : steps) {
    auto mig = validate_migration(m);
    if (mig.isError()) {
      return Error(mig.error().message);
    }
    auto from_r = migration_from_version(m);
    if (from_r.isError()) {
      return Error(from_r.error().message);
    }
    auto to_r = migration_to_version(m);
    if (to_r.isError()) {
      return Error(to_r.error().message);
    }
    const Version from_v = from_r.value();
    const Version to_v = to_r.value();
    if (version::assert_same_repr(from_v, to_v).isError()) {
      return Error(version::assert_same_repr(from_v, to_v).error().message);
    }
    if (kind == version::ChainKind::Integer) {
      if (to_v.integer != from_v.integer + 1) {
        return Error("version gap: migration must advance by 1 (" + from_v.to_string() + " -> " +
                     to_v.to_string() + ")");
      }
    } else if (to_v.compare(from_v) <= 0) {
      return Error("semver migration must increase (" + from_v.to_string() + " -> " + to_v.to_string() + ")");
    }
    const std::string key = from_v.storage_key();
    if (from_to.contains(key)) {
      return Error("duplicate migration fromVersion " + from_v.to_string());
    }
    from_to[key] = to_v;
    from_versions.push_back(from_v);
  }

  if (from_versions.empty()) {
    return Ok();
  }

  std::sort(from_versions.begin(), from_versions.end(),
            [](const Version& a, const Version& b) { return a.compare(b) < 0; });
  Version cursor = from_versions.front();
  std::set<std::string> reachable;
  while (from_to.contains(cursor.storage_key())) {
    reachable.insert(cursor.storage_key());
    cursor = from_to.at(cursor.storage_key());
  }

  for (const Version& orphan : from_versions) {
    if (!reachable.contains(orphan.storage_key())) {
      return Error("unreachable migration fromVersion " + orphan.to_string());
    }
  }
  return Ok();
}

inline Result<void> validate_migrations(const Json& migrations) {
  auto structure = validate_migrations_structure(migrations);
  if (structure.isError()) {
    return structure;
  }
  auto steps_r = migrations_steps_array(migrations);
  if (steps_r.isError()) {
    return Error(steps_r.error().message);
  }
  const Json& steps = steps_r.value();
  for (const auto& m : steps) {
    auto handlers = validate_custom_handlers(m);
    if (handlers.isError()) {
      return handlers;
    }
  }
  return Ok();
}

inline Result<std::vector<std::string>> validate_migrations_with_warnings(const Json& migrations) {
  auto structure = validate_migrations_structure(migrations);
  if (structure.isError()) {
    return Error(structure.error().message);
  }
  auto steps_r = migrations_steps_array(migrations);
  if (steps_r.isError()) {
    return Error(steps_r.error().message);
  }
  const Json& steps = steps_r.value();
  std::vector<std::string> all_warnings;
  for (const auto& m : steps) {
    auto mig = validate_migration(m);
    if (mig.isError()) {
      return Error(mig.error().message);
    }
    const std::vector<std::string>& w = mig.value();
    all_warnings.insert(all_warnings.end(), w.begin(), w.end());
    auto handlers = validate_custom_handlers(m);
    if (handlers.isError()) {
      return Error(handlers.error().message);
    }
  }
  return Ok(std::move(all_warnings));
}

struct MigrateOptions {
  std::optional<int> from_version;
  std::optional<int> to_version;
  std::optional<std::string> from_version_string;
  std::optional<std::string> to_version_string;
};

inline Result<std::optional<Version>> resolve_version_option(
    const std::optional<int>& as_int, const std::optional<std::string>& as_string) {
  if (as_string.has_value()) {
    auto parsed = version::parse_semver_string(*as_string);
    if (parsed.isError()) {
      return Error(parsed.error().message);
    }
    Version out;
    out.repr = version::Repr::Semver;
    out.semver = std::move(parsed).value();
    return Ok(std::optional<Version>(std::move(out)));
  }
  if (as_int.has_value()) {
    return Ok(std::optional<Version>(Version::from_int(*as_int)));
  }
  return Ok(std::optional<Version>{});
}

class MigrationEngine {
 public:
  explicit MigrationEngine(std::string schema_version_path = pointer::kDefaultSchemaVersionPointer)
      : version_path_(std::move(schema_version_path)) {}

  [[nodiscard]] const std::string& version_path() const { return version_path_; }

  void registerHandler(std::string handler, CustomOpFn fn) {
    register_custom_op(std::move(handler), std::move(fn));
  }

  Result<void> validate(const Json& migrations) const {
    (void)this;
    return validate_migrations(migrations);
  }

  Result<Json> migrate(Json input, const Json& catalog, MigrateOptions options = {}) {
    if (!input.is_object() && !input.is_array()) {
      return Error("document must be object or array");
    }
    auto steps_r = migrations_steps_array(catalog);
    if (steps_r.isError()) {
      return Error(steps_r.error().message);
    }
    const Json& migrations = steps_r.value();
    auto validated = validate(catalog);
    if (validated.isError()) {
      return Error(validated.error().message);
    }

    auto kind_r = version::migration_chain_kind(migrations);
    if (kind_r.isError()) {
      return Error(kind_r.error().message);
    }
    const version::ChainKind kind = kind_r.value();

    Version from_version;
    auto from_opt =
        resolve_version_option(options.from_version, options.from_version_string);
    if (from_opt.isError()) {
      return Error(from_opt.error().message);
    }
    if (from_opt.value().has_value()) {
      from_version = *from_opt.value();
    } else {
      auto detected = read_document_version(input, version_path_, kind);
      if (detected.isError()) {
        return Error(detected.error().message);
      }
      from_version = detected.value();
    }

    Version to_version;
    auto to_opt = resolve_version_option(options.to_version, options.to_version_string);
    if (to_opt.isError()) {
      return Error(to_opt.error().message);
    }
    if (to_opt.value().has_value()) {
      to_version = *to_opt.value();
    } else {
      auto latest = chain_latest_version(migrations);
      if (latest.isError()) {
        return Error(latest.error().message);
      }
      to_version = latest.value();
    }

    if (version::assert_same_repr(from_version, to_version).isError()) {
      return Error(version::assert_same_repr(from_version, to_version).error().message);
    }

    auto plan_r = plan_chain(migrations, from_version, to_version);
    if (plan_r.isError()) {
      return Error(plan_r.error().message);
    }
    std::vector<const Json*> plan = std::move(plan_r).value();
    Json working = std::move(input);
    for (const Json* migration : plan) {
      auto step = apply_migration_ops(working, *migration);
      if (step.isError()) {
        return Error(step.error().message);
      }
      working = std::move(step).value();
      auto next_r = migration_to_version(*migration);
      if (next_r.isError()) {
        return Error(next_r.error().message);
      }
      auto bumped = bump_document_version(working, version_path_, next_r.value());
      if (bumped.isError()) {
        return Error(bumped.error().message);
      }
    }
    return Ok(std::move(working));
  }

  Result<Json> migrateAtomic(const Json& input, const Json& catalog, MigrateOptions options = {}) {
    return migrate(Json(input), catalog, std::move(options));
  }

 private:
  std::string version_path_;
};

inline Result<Json> migrate_chain(Json input, const Json& catalog, MigrateOptions options = {}) {
  MigrationEngine engine;
  return engine.migrate(std::move(input), catalog, std::move(options));
}

inline Result<Json> migrate_chain_atomic(const Json& input, const Json& catalog, MigrateOptions options = {}) {
  MigrationEngine engine;
  return engine.migrateAtomic(input, catalog, std::move(options));
}

}  // namespace convoy
