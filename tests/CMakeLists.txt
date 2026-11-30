add_executable(test_unit test_unit.cpp)
target_link_libraries(test_unit PRIVATE convoy::convoy)
target_compile_options(test_unit PRIVATE -Wall -Wextra -Wpedantic)

add_executable(test_conformance test_conformance.cpp)
target_link_libraries(test_conformance PRIVATE convoy::convoy)
target_compile_options(test_conformance PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(test_conformance PRIVATE
  CONVOY_CONFORMANCE_DIR="${CMAKE_SOURCE_DIR}/conformance/cases"
  CONVOY_REPO_ROOT="${CMAKE_SOURCE_DIR}")

add_executable(test_pointer test_pointer.cpp)
target_link_libraries(test_pointer PRIVATE convoy::convoy)
target_compile_options(test_pointer PRIVATE -Wall -Wextra -Wpedantic)

add_test(NAME test_unit COMMAND test_unit)
add_test(NAME test_pointer COMMAND test_pointer)
add_test(NAME test_conformance COMMAND test_conformance)

add_test(NAME install_smoke COMMAND bash ${CMAKE_SOURCE_DIR}/tests/install_smoke/run.sh)
set_tests_properties(install_smoke PROPERTIES LABELS install RUN_SERIAL TRUE)

add_test(NAME schema_validation COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/validate-migrations-schema.sh)
set_tests_properties(schema_validation PROPERTIES LABELS schema RUN_SERIAL TRUE)