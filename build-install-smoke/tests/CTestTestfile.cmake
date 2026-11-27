# CMake generated Testfile for 
# Source directory: /agent/repos/tmp-36e4038af5fcc8e0/tests
# Build directory: /agent/repos/tmp-36e4038af5fcc8e0/build-install-smoke/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[test_unit]=] "/agent/repos/tmp-36e4038af5fcc8e0/build-install-smoke/tests/test_unit")
set_tests_properties([=[test_unit]=] PROPERTIES  _BACKTRACE_TRIPLES "/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;11;add_test;/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;0;")
add_test([=[test_conformance]=] "/agent/repos/tmp-36e4038af5fcc8e0/build-install-smoke/tests/test_conformance")
set_tests_properties([=[test_conformance]=] PROPERTIES  _BACKTRACE_TRIPLES "/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;12;add_test;/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;0;")
add_test([=[install_smoke]=] "bash" "/agent/repos/tmp-36e4038af5fcc8e0/tests/install_smoke/run.sh")
set_tests_properties([=[install_smoke]=] PROPERTIES  LABELS "install" _BACKTRACE_TRIPLES "/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;14;add_test;/agent/repos/tmp-36e4038af5fcc8e0/tests/CMakeLists.txt;0;")
