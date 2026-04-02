# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

file(MAKE_DIRECTORY
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-src"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-build"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/tmp"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/src/googletest-populate-stamp"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/src"
  "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/src/googletest-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/src/googletest-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/Users/alex/Desktop/quant_dev/Crypto/OMM_test/HedgeX/build/_deps/googletest-subbuild/googletest-populate-prefix/src/googletest-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
