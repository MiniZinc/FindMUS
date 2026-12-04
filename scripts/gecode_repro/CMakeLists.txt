# Builds repro.cpp against an installed Gecode: -DGecode_ROOT=<prefix>.
cmake_minimum_required(VERSION 3.12)
project(gecode_repro CXX)
set(CMAKE_CXX_STANDARD 17)

# Gecode's targets link Threads::Threads.
find_package(Threads REQUIRED)
find_package(Gecode REQUIRED CONFIG)
add_executable(repro repro.cpp)
# minizinc-vendor's package names its libraries *_static; an ordinary Gecode
# install names them without a suffix.
foreach(lib gecodeint gecodesearch gecodekernel gecodesupport)
  if(TARGET Gecode::${lib}_static)
    target_link_libraries(repro PRIVATE Gecode::${lib}_static)
  else()
    target_link_libraries(repro PRIVATE Gecode::${lib})
  endif()
endforeach()
