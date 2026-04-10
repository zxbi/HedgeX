# CMake generated Testfile for 
# Source directory: /Users/alex/Desktop/OMM/HedgeX/tests
# Build directory: /Users/alex/Desktop/OMM/HedgeX/build/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(UnitTests "/Users/alex/Desktop/OMM/HedgeX/build/tests/unit_tests")
set_tests_properties(UnitTests PROPERTIES  _BACKTRACE_TRIPLES "/Users/alex/Desktop/OMM/HedgeX/tests/CMakeLists.txt;43;add_test;/Users/alex/Desktop/OMM/HedgeX/tests/CMakeLists.txt;0;")
subdirs("../_deps/googletest-build")
