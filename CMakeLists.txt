cmake_minimum_required(VERSION 3.16)
project(NetGameSimMPI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(
  ngs_core
  mpi_runtime/src/core.cpp
)

target_include_directories(ngs_core PUBLIC mpi_runtime/include)

add_executable(graph_export tools/graph_export/src/main.cpp)
target_link_libraries(graph_export PRIVATE ngs_core)

add_executable(partition_graph tools/partition/src/main.cpp)
target_link_libraries(partition_graph PRIVATE ngs_core)

find_package(MPI)

if(MPI_FOUND)
  add_executable(ngs_mpi mpi_runtime/src/main.cpp)
  target_compile_definitions(ngs_mpi PRIVATE NGS_ENABLE_MPI=1)
  target_link_libraries(ngs_mpi PRIVATE ngs_core MPI::MPI_CXX)
else()
  add_executable(ngs_mpi mpi_runtime/src/main.cpp)
  target_link_libraries(ngs_mpi PRIVATE ngs_core)
endif()

add_executable(ngs_tests tests/test_main.cpp)
target_link_libraries(ngs_tests PRIVATE ngs_core)
