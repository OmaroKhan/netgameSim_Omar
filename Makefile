CXX = clang++
MPI_CXX ?= mpicxx
SDKROOT := $(shell xcrun --show-sdk-path)
CXXFLAGS ?= -std=c++17 -Wall -Wextra -pedantic -O2 -isystem $(SDKROOT)/usr/include/c++/v1
INCLUDES = -I./mpi_runtime/include
CORE_SRC = mpi_runtime/src/core.cpp

all: graph_export partition_graph ngs_tests ngs_mpi

graph_export: tools/graph_export/src/main.cpp $(CORE_SRC)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $^ -o $@

partition_graph: tools/partition/src/main.cpp $(CORE_SRC)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $^ -o $@

ngs_tests: tests/test_main.cpp $(CORE_SRC)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $^ -o $@

ngs_mpi: mpi_runtime/src/main.cpp $(CORE_SRC)
	@if command -v $(MPI_CXX) >/dev/null 2>&1; then \
		$(MPI_CXX) $(CXXFLAGS) -DNGS_ENABLE_MPI=1 $(INCLUDES) $^ -o $@; \
	else \
		$(CXX) $(CXXFLAGS) $(INCLUDES) $^ -o $@; \
	fi

test: ngs_tests
	./ngs_tests

clean:
	rm -f graph_export partition_graph ngs_tests ngs_mpi
