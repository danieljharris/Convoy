#include <convoy.hpp>

#include <iostream>
#include <string>

using convoy::Json;
using convoy::MigrationEngine;
using convoy::MigrateOptions;
using convoy::pointer::get_value;
using convoy::pointer::parse_tokens;
using convoy::pointer::resolve_ptr;
using convoy::pointer::set_at;

static int failures = 0;

static void expect(bool cond, const char* label) {
  if (!cond) {
    ++failures;
    std::cerr << "FAIL: " << label << '\n';
  }
}

int main() {
  Json doc = Json::parse(R"({"": 0, "a": {"": {"b": 2}}, "version": 1, "schemaVersion": 0})");

  auto empty_key = get_value(doc, "/");
  expect(!empty_key.isError() && empty_key.value() == 0, "single slash addresses empty object key");

  auto nested = get_value(doc, "/a//b");
  expect(!nested.isError() && nested.value() == 2, "preserve empty path segment in /a//b");

  auto root = get_value(doc, "");
  expect(!root.isError() && root.value() == doc, "empty pointer is document root");

  auto hash_tokens = parse_tokens("#");
  expect(hash_tokens.isError(), "reject # as plain pointer (fragment, not root)");

  auto hash_get = get_value(doc, "#");
  expect(hash_get.isError(), "# does not resolve to document root");

  Json hash_scratch = doc;
  auto hash_set = set_at(hash_scratch, "#", Json::object({{"hijack", true}}));
  expect(hash_set.isError() && hash_scratch == doc, "# must not replace document root");

  auto slash_is_not_root = resolve_ptr(doc, "/");
  expect(slash_is_not_root.isOk() && slash_is_not_root.value() != &doc,
          "/ must not resolve to document root");

  auto dotdot = get_value(doc, "/a/..");
  expect(dotdot.isError(), "/a/.. is a literal key path, not parent (missing key)");

  auto bad_rel = parse_tokens("foo");
  expect(bad_rel.isError(), "reject relative pointer without leading slash");

  auto bad_esc = parse_tokens("/a~2");
  expect(bad_esc.isError(), "reject invalid ~ escape");

  auto bad_end = parse_tokens("/a~");
  expect(bad_end.isError(), "reject incomplete escape at end");

  auto ok_esc = parse_tokens("/a~1b");
  expect(!ok_esc.isError(), "accept ~1 escape");

  Json scratch = doc;
  auto root_set = set_at(scratch, "", Json::object({{"only", true}}));
  expect(!root_set.isError() && scratch["only"].get<bool>(), "empty pointer can replace root");
  scratch = doc;

  auto no_root_remove = convoy::pointer::remove_at(scratch, "");
  expect(no_root_remove.isError(), "cannot remove via root pointer");

  MigrationEngine schema_engine{"/schemaVersion"};
  const Json migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "ops": [{ "op": "set", "path": "/payload", "value": true }]
    }
  ])");
  Json input{{"version", 99}, {"schemaVersion", 0}};
  const Json before = input;
  auto out = schema_engine.migrateAtomic(input, migrations, MigrateOptions{});
  expect(!out.isError(), "migrate with custom schema version path");
  if (!out.isError()) {
    expect(out.value()["version"] == 99, "application /version unchanged");
    expect(out.value()["schemaVersion"] == 1, "schemaVersion bumped");
    expect(out.value()["payload"] == true, "ops applied");
  }
  expect(input == before, "atomic migrate leaves input unchanged");

  Json fail_input{{"version", 0}, {"y", 1}};
  const Json fail_before = fail_input;
  const Json fail_migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "ops": [
        { "op": "set", "path": "/y", "value": 2 },
        { "op": "remove", "path": "/missing" }
      ]
    }
  ])");
  MigrationEngine default_engine;
  auto failed = default_engine.migrateAtomic(fail_input, fail_migrations, MigrateOptions{});
  expect(failed.isError(), "failed step reports error");
  expect(fail_input == fail_before, "input unchanged after failed atomic migrate");

  if (failures != 0) {
    return 1;
  }
  std::cout << "test_pointer: ok\n";
  return 0;
}