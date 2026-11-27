add_executable(cpp_profile_chain cpp_profile_chain.cpp)
target_link_libraries(cpp_profile_chain PRIVATE json-migrate::json-migrate)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_executable(cpp_profile_chain_try_expr cpp_profile_chain_try_expr.cpp)
  target_link_libraries(cpp_profile_chain_try_expr PRIVATE json-migrate::json-migrate)
endif()