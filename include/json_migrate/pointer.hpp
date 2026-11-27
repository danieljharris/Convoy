#pragma once

#include "error.hpp"

#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace json_migrate::pointer {

inline std::string unescape_token(std::string_view token) {
  std::string out;
  out.reserve(token.size());
  for (std::size_t i = 0; i < token.size(); ++i) {
    if (token[i] == '~' && i + 1 < token.size()) {
      if (token[i + 1] == '0') {
        out.push_back('~');
        ++i;
      } else if (token[i + 1] == '1') {
        out.push_back('/');
        ++i;
      } else {
        out.push_back(token[i]);
      }
    } else {
      out.push_back(token[i]);
    }
  }
  return out;
}

inline std::vector<std::string> tokens(std::string_view pointer) {
  std::vector<std::string> out;
  if (pointer.empty() || pointer == "#") {
    return out;
  }
  if (!pointer.starts_with('/')) {
    return {};
  }
  std::size_t start = 1;
  for (std::size_t i = 1; i <= pointer.size(); ++i) {
    if (i == pointer.size() || pointer[i] == '/') {
      if (i > start) {
        out.push_back(unescape_token(pointer.substr(start, i - start)));
      }
      start = i + 1;
    }
  }
  return out;
}

inline MigrateResult<std::size_t> parse_index(std::string_view token) {
  std::size_t value = 0;
  const auto* begin = token.data();
  const auto* end = token.data() + token.size();
  const auto [ptr, ec] = std::from_chars(begin, end, value);
  if (ec != std::errc{} || ptr != end) {
    return migrate_fail<std::size_t>("invalid array index: " + std::string(token));
  }
  return MigrateResult<std::size_t>(value);
}

template <typename T>
inline MigrateResult<T> forward_error(const MigrateResult<std::size_t>& err) {
  return migrate_fail<T>(err.error());
}

inline MigrateResult<const Json*> resolve_ptr(const Json& doc, std::string_view pointer) {
  const Json* cur = &doc;
  for (const auto& raw : tokens(pointer)) {
    if (cur->is_array()) {
      auto idx = parse_index(raw);
      if (idx.isError()) {
        return forward_error<const Json*>(idx);
      }
      if (idx.value() >= cur->size()) {
        return migrate_fail<const Json*>("array index out of range", {}, std::string(pointer));
      }
      cur = &(*cur)[idx.value()];
    } else if (cur->is_object()) {
      auto it = cur->find(raw);
      if (it == cur->end()) {
        return migrate_fail<const Json*>("key not found: " + raw, {}, std::string(pointer));
      }
      cur = &it.value();
    } else {
      return migrate_fail<const Json*>("cannot traverse scalar", {}, std::string(pointer));
    }
  }
  return cur;
}

inline MigrateResult<Json*> resolve_mut(Json& doc, std::string_view pointer) {
  Json* cur = &doc;
  for (const auto& raw : tokens(pointer)) {
    if (cur->is_array()) {
      auto idx = parse_index(raw);
      if (idx.isError()) {
        return forward_error<Json*>(idx);
      }
      if (idx.value() >= cur->size()) {
        return migrate_fail<Json*>("array index out of range", {}, std::string(pointer));
      }
      cur = &(*cur)[idx.value()];
    } else if (cur->is_object()) {
      if (!cur->contains(raw)) {
        return migrate_fail<Json*>("key not found: " + raw, {}, std::string(pointer));
      }
      cur = &(*cur)[raw];
    } else {
      return migrate_fail<Json*>("cannot traverse scalar", {}, std::string(pointer));
    }
  }
  return cur;
}

inline MigrateResult<Json> get_value(const Json& doc, std::string_view pointer) {
  auto resolved = resolve_ptr(doc, pointer);
  if (resolved.isError()) {
    return migrate_fail<Json>(resolved.error());
  }
  return *resolved.value();
}

inline MigrateResult<Json*> resolve_parent(Json& doc, std::string_view pointer, std::string& leaf) {
  const auto toks = tokens(pointer);
  if (toks.empty()) {
    return migrate_fail<Json*>("pointer must name a value", {}, std::string(pointer));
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
    } else {
      cur = &(*cur)[toks[i]];
    }
  }
  return cur;
}

inline MigrateResult<void> set_at(Json& doc, std::string_view pointer, Json value) {
  if (tokens(pointer).empty()) {
    doc = std::move(value);
    return {};
  }
  std::string leaf;
  auto parent = resolve_parent(doc, pointer, leaf);
  if (parent.isError()) {
    return migrate_fail<void>(parent.error());
  }
  Json* cur = parent.value();
  if (cur->is_array()) {
    auto idx = parse_index(leaf);
    if (idx.isError()) {
      return migrate_fail<void>(idx.error());
    }
    if (idx.value() >= cur->size()) {
      return migrate_fail<void>("array index out of range", "set", std::string(pointer));
    }
    (*cur)[idx.value()] = std::move(value);
    return {};
  }
  if (!cur->is_object()) {
    return migrate_fail<void>("set parent must be object", "set", std::string(pointer));
  }
  (*cur)[leaf] = std::move(value);
  return {};
}

inline MigrateResult<void> remove_at(Json& doc, std::string_view pointer) {
  const auto toks = tokens(pointer);
  if (toks.empty()) {
    return migrate_fail<void>("cannot remove root", "remove", std::string(pointer));
  }
  std::string leaf;
  auto parent = resolve_parent(doc, pointer, leaf);
  if (parent.isError()) {
    return migrate_fail<void>(parent.error());
  }
  Json* cur = parent.value();
  if (cur->is_array()) {
    auto idx = parse_index(leaf);
    if (idx.isError()) {
      return migrate_fail<void>(idx.error());
    }
    if (idx.value() >= cur->size()) {
      return migrate_fail<void>("array index out of range", "remove", std::string(pointer));
    }
    cur->erase(cur->begin() + static_cast<std::ptrdiff_t>(idx.value()));
    return {};
  }
  if (!cur->is_object() || !cur->contains(leaf)) {
    return migrate_fail<void>("key not found", "remove", std::string(pointer));
  }
  cur->erase(leaf);
  return {};
}

}  // namespace json_migrate::pointer