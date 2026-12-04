
if (NOT CLANG_FORMAT_EXECUTABLE)
  find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format clang-format-11 clang-format-10 clang-format-9)
endif()

set(CLANG_FORMAT_FLAGS "-i" CACHE STRING "Flags passed to the clang-format executable")

if (CLANG_FORMAT_EXECUTABLE)
  # findMUS's own sources only: not the vendored Minisat (mapsolvers/), nor
  # build trees or SDKs that may sit inside the source tree.
  set(FORMAT_FILES)
  foreach(dir src lib include tests examples/cpp)
    file(GLOB_RECURSE dir_files
      ${PROJECT_SOURCE_DIR}/${dir}/*.c
      ${PROJECT_SOURCE_DIR}/${dir}/*.cpp
      ${PROJECT_SOURCE_DIR}/${dir}/*.h
      ${PROJECT_SOURCE_DIR}/${dir}/*.hh
      ${PROJECT_SOURCE_DIR}/${dir}/*.hpp
    )
    list(APPEND FORMAT_FILES ${dir_files})
  endforeach()

  separate_arguments(CLANG_FORMAT_FLAGS_LIST NATIVE_COMMAND ${CLANG_FORMAT_FLAGS})
  add_custom_target(format
    COMMAND ${CLANG_FORMAT_EXECUTABLE} ${CLANG_FORMAT_FLAGS_LIST} ${FORMAT_FILES}
    COMMENT "Running ${CLANG_FORMAT_EXECUTABLE} on all source files"
  )
endif()

