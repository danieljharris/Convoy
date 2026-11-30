#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 0 ok, 1 error, 2 warn */
typedef int convoy_status_t;

typedef struct convoy_custom_result {
  convoy_status_t status;
  char* doc_json;
  char* message;
} convoy_custom_result;

/** Implemented in Rust; called from C++ for registered custom handlers. */
convoy_custom_result convoy_invoke_rust_handler(const char* handler_name, const char* doc_json,
                                                const char* op_json);

typedef struct convoy_engine convoy_engine;

convoy_engine* convoy_engine_create(const char* version_path);
void convoy_engine_destroy(convoy_engine* engine);

/** Registers a custom handler name; Rust must store the closure before calling this. */
void convoy_engine_register_rust_handler(const char* handler_name);

/** JSON envelope: {status, value?, message?, warnings?}. Caller frees with convoy_free_string. */
char* convoy_engine_validate(convoy_engine* engine, const char* catalog_json);

char* convoy_engine_migrate_atomic(convoy_engine* engine, const char* input_json,
                                   const char* catalog_json, int has_from_version, int from_version,
                                   int has_to_version, int to_version);

/** When `from_version_str` / `to_version_str` are non-null, they override the integer options. */
char* convoy_engine_migrate_atomic_str(
    convoy_engine* engine, const char* input_json, const char* catalog_json, int has_from_version,
    int from_version, const char* from_version_str, int has_to_version, int to_version,
    const char* to_version_str);

char* convoy_merge_migration_steps_json(const char* steps_json);
char* convoy_migrations_steps_array_json(const char* catalog_json);

/**
 * Compare document schema version (engine version_path) to catalog latest.
 * Envelope error when document is newer than the catalog supports.
 */
char* convoy_schema_version_status_json(convoy_engine* engine, const char* catalog_json,
                                        const char* document_json);

void convoy_free_string(char* s);

#ifdef __cplusplus
}
#endif