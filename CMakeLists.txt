# 3.12 for <Package>_ROOT hints in find_package (policy CMP0074), which the
# CI builds use to find Gecode and CBC.
cmake_minimum_required (VERSION 3.12)
project (findMUS CXX C)

option(BUILD_FINDMUS_EXAMPLES "Build set of cpp example SubProblems" OFF)
option(BUILD_FINDMUS_TESTS "Build the MUS enumeration tests" OFF)
option(FINDMUS_VALGRIND_TESTS "Also run a few quick tests under Valgrind (needs BUILD_FINDMUS_TESTS)" OFF)
option(MZN_SUPPORTS_SHRINK "Indicate that minizinc supports native shrink" OFF)

message("-- Configuring: C++ options")
include(cmake-helpers/configure_cpp_17.cmake)

message("-- Configuring: libminzinc")
include(cmake-helpers/configure_libminizinc.cmake)

message("-- Configuring: Minisat")
include(cmake-helpers/configure_minisat.cmake)

#### #### #### #### #### #### ####
include_directories(${minisat_SOURCE_DIR})

include_directories("include" ${CMAKE_BINARY_DIR})

# The version number.
set (findMUS_VERSION_MAJOR 2)
set (findMUS_VERSION_MINOR 11)
set (findMUS_VERSION_PATCH 1)

add_library(hiermus
  lib/SubProblem.cpp
  lib/Node.cpp
  lib/string_utils.cpp
  lib/path_utils.cpp
  lib/MusEnumerator.cpp
  lib/Marco.cpp
  lib/ReMUS.cpp
  lib/HierMUSEnumer.cpp
  lib/OldMUSEnumer.cpp
  lib/FznSubProblem.cpp
  lib/SetTrie.cpp
  lib/Types.cpp
  lib/Selection.cpp
  lib/SubsetMap.cpp
  lib/MinisatSubsetMap.cpp
  lib/Options.cpp
  lib/NamePathMap.cpp

  include/SubProblem.h
  include/Node.h
  include/string_utils.h
  include/path_utils.h
  include/SubsetMap.h
  include/MusEnumerator.h
  include/Marco.h
  include/ReMUS.h
  include/HierMUSEnumer.h
  include/OldMUSEnumer.h
  include/FznSubProblem.h
  include/SetTrie.h
  include/Types.h
  include/Selection.h
  include/MinisatSubsetMap.h
  include/Options.h
  include/NamePathMap.h
)

target_link_libraries(hiermus minisat-lib-static)
target_compile_definitions(hiermus PRIVATE
  FINDMUS_VERSION="${findMUS_VERSION_MAJOR}.${findMUS_VERSION_MINOR}.${findMUS_VERSION_PATCH}")

if(libminizinc_FOUND)
    add_executable(findMUS src/findMUS.cpp)
    target_link_libraries(findMUS hiermus mzn ${CMAKE_THREAD_LIBS_INIT})
    if(MZN_SUPPORTS_SHRINK)
      target_compile_definitions(hiermus PRIVATE MZN_SUPPORTS_SHRINK)
    endif()

    if(BUILD_FINDMUS_EXAMPLES)
      target_include_directories(findMUS PRIVATE examples/cpp)
      add_library(findmus_examples
        examples/cpp/DemoSubProblems.cpp
        examples/cpp/DemoSubProblems.h
        examples/cpp/FileSP.cpp
        examples/cpp/FileSP.h
      )
      target_compile_definitions(hiermus PRIVATE BUILD_FINDMUS_EXAMPLES)
      target_compile_definitions(findMUS PRIVATE BUILD_FINDMUS_EXAMPLES)
      target_link_libraries(findMUS findmus_examples)
    endif()

    if(BUILD_FINDMUS_TESTS)
      enable_testing()

      # Enumeration algorithms against the oracle specs in examples/specs.
      add_executable(tests tests/tests.cpp examples/cpp/FileSP.cpp)
      target_include_directories(tests PRIVATE examples/cpp)
      target_compile_definitions(tests PRIVATE FINDMUS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
      target_link_libraries(tests hiermus mzn ${CMAKE_THREAD_LIBS_INIT})
      add_test(NAME oracle COMMAND tests)
      # The same tests twice with the heap rearranged in between: the search
      # must not depend on where nodes are allocated.
      add_test(NAME oracle-determinism COMMAND tests --determinism)

      # Library pieces that need no solver.
      add_executable(unit_tests tests/unit_tests.cpp)
      target_link_libraries(unit_tests hiermus mzn ${CMAKE_THREAD_LIBS_INIT})
      add_test(NAME unit COMMAND unit_tests)

      # The findMUS binary on real models. Uses POSIX popen, so not on Windows.
      if(NOT WIN32)
        add_executable(e2e_tests tests/e2e_tests.cpp)
        add_dependencies(e2e_tests findMUS)
        add_test(NAME e2e
                 COMMAND e2e_tests $<TARGET_FILE:findMUS>
                         ${CMAKE_BINARY_DIR}/findmus.msc ${CMAKE_SOURCE_DIR})
      endif()

      # A few quick cases under Valgrind memcheck. Each findMUS run takes about
      # 15 seconds under Valgrind instead of 0.3, so only a handful are run.
      # Select them with `ctest -L valgrind`, or skip them with `-LE valgrind`.
      if(FINDMUS_VALGRIND_TESTS)
        find_program(VALGRIND_EXECUTABLE valgrind)
        if(NOT VALGRIND_EXECUTABLE)
          message(FATAL_ERROR "FINDMUS_VALGRIND_TESTS is ON but valgrind was not found")
        endif()
        # mimalloc (inside libminizinc) makes operator delete call free(), so
        # mismatched-free reports are noise; see tests/valgrind.supp.
        set(VALGRIND_CMD ${VALGRIND_EXECUTABLE} -q --error-exitcode=99
            --leak-check=no --show-mismatched-frees=no
            --suppressions=${CMAKE_SOURCE_DIR}/tests/valgrind.supp)
        set(LATIN ${CMAKE_SOURCE_DIR}/examples/minizinc/latin_squares/latin_squares.mzn)

        add_test(NAME valgrind-unit COMMAND ${VALGRIND_CMD} $<TARGET_FILE:unit_tests>)
        # The table's 1 s limit (-t) only guards against hangs; Valgrind is
        # far slower, so allow each run a minute.
        add_test(NAME valgrind-oracle COMMAND ${VALGRIND_CMD} $<TARGET_FILE:tests>
                 --timelimit 60000)
        add_test(NAME valgrind-enumerate
                 COMMAND ${VALGRIND_CMD} $<TARGET_FILE:findMUS> ${LATIN}
                         -a --output-brief --no-progress)
        add_test(NAME valgrind-old-enumer
                 COMMAND ${VALGRIND_CMD} $<TARGET_FILE:findMUS> ${LATIN}
                         -a --output-brief --no-progress --use-old-enumer)
        add_test(NAME valgrind-json-stream
                 COMMAND ${VALGRIND_CMD} $<TARGET_FILE:findMUS>
                         ${CMAKE_SOURCE_DIR}/tests/models/quoted_names.mzn --json-stream)
        set_tests_properties(valgrind-unit valgrind-oracle valgrind-enumerate
                             valgrind-old-enumer valgrind-json-stream
                             PROPERTIES LABELS valgrind)
      endif()
    endif()

    include(GNUInstallDirs)

    file(RELATIVE_PATH REL_INSTALL_BINARY ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/minizinc/solvers ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/findMUS)
    configure_file(findmus.msc.in findmus.msc)

      install(TARGETS findMUS
              RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
              LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
              ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES ${CMAKE_BINARY_DIR}/findmus.msc 
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/minizinc/solvers)

else()
    message("Error: Could not find MiniZinc library. findMUS cannot be compiled. Install libminizinc from source and set CMAKE_PREFIX_PATH or libminizinc_DIR.")
endif()

# -------------------------------------------------------------------------------------------------------------------
#  -- Support Actions
include(cmake-helpers/format.cmake)
