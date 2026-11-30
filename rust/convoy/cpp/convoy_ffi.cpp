#include "convoy_ffi.h"

#include <convoy.hpp>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

struct convoy_engine {
  convoy::MigrationEngine engine;
};

namespace {

char* dup_cstr(const std::string& s) {
  char* out = static_cast<char*>(std::malloc(s.size() + 1));
  if (!out) {
    return nullptr;
  }
  std::memcpy(out, s.data(), s.size());
  out[s.size()] = '\0';
  return out;
}

convoy::Json envelope_error(const std::string& message) {
  return convoy::Json{{"status", "error"}, {"message", message}};
}

convoy::Json envelope_ok(const convoy::Json& value = convoy::Json::object()) {
  convoy::Json out{{"status", "ok"}};
  if (!value.is_null()) {
    out["value"] = value;
  }
  return out;
}

convoy::Json envelope_warn_value(const convoy::Json& value, const std::string& warning) {
  return convoy::Json{{"status", "warn"},
                      {"value", value},
                      {"warnings", convoy::Json::array({warning})}};
}

convoy::Json envelope_warn_void(const std::string& warning) {
  return convoy::Json{{"status", "warn"}, {"warnings", convoy::Json::array({warning})}};
}

template <typename T>
char* encode_result(const convoy::Result<T>& result) {
  convoy::Json env;
  if (result.isError()) {
    env = envelope_error(result.error().message);
  } else if (result.isWarn()) {
    if constexpr (std::is_same_v<T, void>) {
      env = envelope_warn_void(result.warning().message);
    } else {
      env = envelope_warn_value(result.value(), result.warning().message);
    }
  } else {
    if constexpr (std::is_same_v<T, void>) {
      env = envelope_ok();
    } else {
      env = envelope_ok(result.value());
    }
  }
  return dup_cstr(env.dump());
}

convoy::Result<void> run_rust_custom_handler(const std::string& handler_name, convoy::Json& doc,
                                             const convoy::Json& op) {
  const std::string doc_json = doc.dump();
  const std::string op_json = op.dump();
  convoy_custom_result cr =
      convoy_invoke_rust_handler(handler_name.c_str(), doc_json.c_str(), op_json.c_str());

  if (cr.doc_json) {
    try {
      doc = convoy::Json::parse(cr.doc_json);
    } catch (const std::exception& e) {
      convoy_free_string(cr.doc_json);
      convoy_free_string(cr.message);
      return convoy::Error(std::string("invalid JSON from Rust handler: ") + e.what());
    }
    convoy_free_string(cr.doc_json);
  }

  const std::string message = cr.message ? std::string(cr.message) : std::string();
  if (cr.message) {
    convoy_free_string(cr.message);
  }

  if (cr.status == 1) {
    return convoy::Error(message.empty() ? "custom handler failed" : message);
  }
  if (cr.status == 2) {
    return convoy::Warn(message.empty() ? "custom handler warning" : message);
  }
  return {};
}

}  // namespace

extern "C" convoy_engine* convoy_engine_create(const char* version_path) {
  const std::string path = version_path ? std::string(version_path) : "/version";
  return new convoy_engine{convoy::MigrationEngine(path)};
}

extern "C" void convoy_engine_destroy(convoy_engine* engine) {
  delete engine;
}

extern "C" void convoy_engine_register_rust_handler(const char* handler_name) {
  if (!handler_name) {
    return;
  }
  const std::string name(handler_name);
  convoy::registerHandler(name, [name](convoy::Json& doc, const convoy::Json& op) -> convoy::Result<void> {
    return run_rust_custom_handler(name, doc, op);
  });
}

extern "C" char* convoy_engine_validate(convoy_engine* engine, const char* catalog_json) {
  if (!engine || !catalog_json) {
    return dup_cstr(envelope_error("null engine or catalog").dump());
  }
  try {
    const convoy::Json catalog = convoy::Json::parse(catalog_json);
    return encode_result<void>(engine->engine.validate(catalog));
  } catch (const std::exception& e) {
    return dup_cstr(envelope_error(std::string("JSON parse error: ") + e.what()).dump());
  }
}

extern "C" char* convoy_engine_migrate_atomic_str(
    convoy_engine* engine, const char* input_json, const char* catalog_json, int has_from_version,
    int from_version, const char* from_version_str, int has_to_version, int to_version,
    const char* to_version_str) {
  if (!engine || !input_json || !catalog_json) {
    return dup_cstr(envelope_error("null engine, input, or catalog").dump());
  }
  try {
    const convoy::Json input = convoy::Json::parse(input_json);
    const convoy::Json catalog = convoy::Json::parse(catalog_json);
    convoy::MigrateOptions options{};
    if (from_version_str != nullptr && from_version_str[0] != '\0') {
      options.from_version_string = from_version_str;
    } else if (has_from_version) {
      options.from_version = from_version;
    }
    if (to_version_str != nullptr && to_version_str[0] != '\0') {
      options.to_version_string = to_version_str;
    } else if (has_to_version) {
      options.to_version = to_version;
    }
    return encode_result<convoy::Json>(engine->engine.migrateAtomic(input, catalog, options));
  } catch (const std::exception& e) {
    return dup_cstr(envelope_error(std::string("JSON parse error: ") + e.what()).dump());
  }
}

extern "C" char* convoy_engine_migrate_atomic(convoy_engine* engine, const char* input_json,
                                            const char* catalog_json, int has_from_version,
                                            int from_version, int has_to_version, int to_version) {
  return convoy_engine_migrate_atomic_str(engine, input_json, catalog_json, has_from_version,
                                          from_version, nullptr, has_to_version, to_version,
                                          nullptr);
}

extern "C" char* convoy_merge_migration_steps_json(const char* steps_json) {
  if (!steps_json) {
    return dup_cstr(envelope_error("null steps").dump());
  }
  try {
    const convoy::Json parsed = convoy::Json::parse(steps_json);
    if (!parsed.is_array()) {
      return dup_cstr(envelope_error("steps must be a JSON array").dump());
    }
    std::vector<convoy::Json> steps;
    steps.reserve(parsed.size());
    for (const auto& item : parsed) {
      steps.push_back(item);
    }
    return encode_result<convoy::Json>(convoy::merge_migration_steps(std::move(steps)));
  } catch (const std::exception& e) {
    return dup_cstr(envelope_error(std::string("JSON parse error: ") + e.what()).dump());
  }
}

extern "C" char* convoy_schema_version_status_json(convoy_engine* engine,
                                                    const char* catalog_json,
                                                    const char* document_json) {
  if (!engine || !catalog_json || !document_json) {
    return dup_cstr(envelope_error("null engine, catalog, or document").dump());
  }
  try {
    const convoy::Json catalog = convoy::Json::parse(catalog_json);
    const convoy::Json document = convoy::Json::parse(document_json);
    auto steps_r = convoy::migrations_steps_array(catalog);
    if (steps_r.isError()) {
      return encode_result<convoy::Json>(convoy::Error(steps_r.error().message));
    }
    const convoy::Json& steps = steps_r.value();
    auto kind_r = convoy::version::migration_chain_kind(steps);
    if (kind_r.isError()) {
      return encode_result<convoy::Json>(convoy::Error(kind_r.error().message));
    }
    const std::string& version_path = engine->engine.version_path();
    auto doc_v_r = convoy::read_document_version(document, version_path, kind_r.value());
    if (doc_v_r.isError()) {
      return encode_result<convoy::Json>(convoy::Error(doc_v_r.error().message));
    }
    auto latest_r = convoy::chain_latest_version(steps);
    if (latest_r.isError()) {
      return encode_result<convoy::Json>(convoy::Error(latest_r.error().message));
    }
    const convoy::Version& doc_v = doc_v_r.value();
    const convoy::Version& latest = latest_r.value();
    if (convoy::version::assert_same_repr(doc_v, latest).isError()) {
      return encode_result<convoy::Json>(
          convoy::Error(convoy::version::assert_same_repr(doc_v, latest).error().message));
    }
    if (doc_v.compare(latest) > 0) {
      return dup_cstr(
          envelope_error("document schema version " + doc_v.to_string() +
                         " is newer than catalog supports (latest " + latest.to_string() + ")")
              .dump());
    }
    convoy::Json info{{"document", doc_v.to_json()}, {"latest", latest.to_json()}};
    return encode_result<convoy::Json>(convoy::Ok(std::move(info)));
  } catch (const std::exception& e) {
    return dup_cstr(envelope_error(std::string("JSON parse error: ") + e.what()).dump());
  }
}

extern "C" char* convoy_migrations_steps_array_json(const char* catalog_json) {
  if (!catalog_json) {
    return dup_cstr(envelope_error("null catalog").dump());
  }
  try {
    const convoy::Json catalog = convoy::Json::parse(catalog_json);
    return encode_result<convoy::Json>(convoy::migrations_steps_array(catalog));
  } catch (const std::exception& e) {
    return dup_cstr(envelope_error(std::string("JSON parse error: ") + e.what()).dump());
  }
}

extern "C" void convoy_free_string(char* s) {
  std::free(s);
}