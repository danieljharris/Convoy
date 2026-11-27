add_executable(cpp_v0_to_v1 cpp_v0_to_v1.cpp)
target_link_libraries(cpp_v0_to_v1 PRIVATE json-migrate::json-migrate)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_executable(cpp_v0_to_v1_try_expr cpp_v0_to_v1_try_expr.cpp)
  target_link_libraries(cpp_v0_to_v1_try_expr PRIVATE json-migrate::json-migrate)
endif()