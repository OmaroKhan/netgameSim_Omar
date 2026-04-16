# CS453 Spring 2026 Course Project

This repository implements a compact end-to-end pipeline for the CS 453 distributed algorithms project:

- connected weighted graph generation with seed capture
- graph partitioning across logical MPI ranks
- FloodMax-style leader election on a partitioned graph
- distributed Dijkstra shortest paths on a partitioned graph
- command-line builds, tests, and reproducible example runs

The project is intentionally structured so the core graph and algorithm logic is shared between the tools, the runtime, and the tests. If MPI is available, `ngs_mpi` is built with real MPI collectives and point-to-point style boundary exchange through `MPI_Alltoallv`. If MPI is not available, the same executable still supports a serial fallback path so the codebase remains testable on a normal compiler.

## Repository Layout

```text
.
├── configs/                    Example run settings
├── experiments/                Reproducible experiment runner and notes
├── netgamesim/                 Upstream dependency location and integration note
├── mpi_runtime/
│   ├── include/ngs/core.hpp    Shared graph, partition, parser, and algorithm APIs
│   └── src/                    Shared implementation plus MPI runtime entry point
├── tools/
│   ├── graph_export/src/       Connected weighted graph generator
│   └── partition/src/          Contiguous and round-robin partitioner
├── tests/                      Runnable correctness checks
├── outputs/                    Suggested location for generated artifacts
├── REPORT.md                   Design and experiment writeup
├── CMakeLists.txt              CMake build
└── Makefile                    Simple fallback build
```

## Graph File Format

Generated graphs are stored in a plain-text format that is easy to inspect and diff.

```text
seed 42
nodes 6
edge 0 1 5
edge 1 2 1
edge 2 3 4
edge 0 4 2
edge 4 5 6
```

Properties:

- node ids are contiguous integers from `0` through `N - 1`
- all edge weights are positive integers
- generation always creates a connected graph by first building a spanning tree
- the random seed is stored in the file for replay

## Partition File Format

```text
ranks 3
owner 0 0
owner 1 0
owner 2 1
owner 3 1
owner 4 2
owner 5 2
```

Each node is owned by exactly one rank. Two strategies are included:

- `contiguous`: adjacent node ids are grouped into contiguous blocks
- `round_robin`: node ownership alternates by modulo rank count

## Build

### Option 1: CMake

```bash
cmake -S . -B build
cmake --build build
```

### Option 2: Make

```bash
make
```

If `mpicxx` is on your path, `make` builds the MPI-enabled runtime. Otherwise it still builds the serial fallback runtime for local testing.

When `ngs_mpi` is built with MPI enabled, run it through `mpirun` with a process count that matches the partition file. A direct invocation like `./ngs_mpi` is only valid for the non-MPI fallback build.

## Tests

The repo includes six runnable tests that cover:

- graph generation invariants
- contiguous partition ownership
- round-robin partition ownership
- leader election agreement
- shortest-path correctness
- graph and partition parser round trips

Run them with either:

```bash
./ngs_tests
```

or

```bash
make test
```

## Reproducible End-to-End Example

Generate a graph:

```bash
./graph_export --nodes 10 --extra-edges 8 --max-weight 15 --seed 20260414 --out outputs/graph.txt
```

Partition it for four ranks:

```bash
./partition_graph --graph outputs/graph.txt --ranks 4 --strategy contiguous --out outputs/part.txt
```

Run leader election with MPI:

```bash
mpirun -n 4 ./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo leader --rounds 16
```

Run distributed Dijkstra from source node `0`:

```bash
mpirun -n 4 ./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo dijkstra --source 0
```

Serial fallback for environments without MPI:

```bash
./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo leader --rounds 16
./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo dijkstra --source 0
```

The repository also includes assignment-style wrapper scripts that match the project brief more closely:

```bash
./tools/graph_export/run.sh configs/small.conf outputs/graph.txt
./tools/partition/run.sh outputs/graph.txt --ranks 4 --strategy contiguous --out outputs/part.txt
```

## Verified MPI Smoke Test

On April 14, 2026, the repository was rebuilt with Open MPI 5.0.9 and verified with real 4-rank runs using:

```bash
./graph_export --nodes 12 --extra-edges 10 --max-weight 20 --seed 20260414 --out outputs/graph_mpi.txt
./partition_graph --graph outputs/graph_mpi.txt --ranks 4 --strategy contiguous --out outputs/part_mpi.txt
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_mpi.txt --algo leader --rounds 20
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_mpi.txt --algo dijkstra --source 0
```

Observed output:

- contiguous leader election: `leader=11 agreed=true iterations=4 messages=128 bytes=512`
- contiguous Dijkstra: `source=0 reachable=true iterations=12 messages=32 bytes=384`

A second run with a round-robin partition showed higher communication:

- round-robin leader election: `leader=11 agreed=true iterations=5 messages=170 bytes=680`
- round-robin Dijkstra: `source=0 reachable=true iterations=12 messages=34 bytes=408`

## Experiments

Two separate experiments are included and reproducible from the repo:

1. Partition strategy experiment:
   Compares contiguous vs round-robin ownership on the same graph and shows the effect on cross-partition traffic.
2. Graph scale experiment:
   Uses a larger graph to show how iterations, messages, and runtime grow with problem size.

Run both with:

```bash
./experiments/run_experiments.sh
```

Outputs are written to `outputs/experiments/`.

## Metrics and Logging

Both algorithms report:

- iteration count
- total cross-partition messages sent
- total estimated bytes sent
- runtime in milliseconds

The Dijkstra runtime also prints the final distance table.

## Correctness Assumptions

- the graph must be connected if you expect one global leader and all nodes to be reachable from the chosen source
- node ids must be unique and contiguous
- Dijkstra requires positive edge weights
- the MPI world size must match the rank count stored in the partition file

## NetGameSim Alignment

The project brief references NetGameSim as the upstream graph source. This repository includes a dedicated `netgamesim/` location and integration note for that upstream dependency, while keeping a lightweight local exporter format so the project remains self-contained and fast to grade.
