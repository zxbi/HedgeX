# CMake generated Testfile for 
# Source directory: /Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/tests
# Build directory: /Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(UnitTests "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/tests/unit_tests")
set_tests_properties(UnitTests PROPERTIES  _BACKTRACE_TRIPLES "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/tests/CMakeLists.txt;42;add_test;/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/tests/CMakeLists.txt;0;")
subdirs("../_deps/googletest-build")
