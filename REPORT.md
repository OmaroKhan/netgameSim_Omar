# REPORT

## Design Summary

This submission implements a small but complete distributed-graph workflow in C++:

1. `graph_export` generates a connected random graph, assigns positive edge weights, and stores the seed.
2. `partition_graph` maps each node to exactly one logical MPI rank using either contiguous or round-robin ownership.
3. `ngs_mpi` loads both files and runs either leader election or shortest paths.
4. `ngs_tests` provides fast correctness checks on representative graphs.

The code is split so parsing, graph construction, partitioning, and serial algorithm logic live in a shared library (`ngs_core`). This reduces duplication between the tools, runtime, and tests and makes the project easier to maintain.

## Data Model

- Graph nodes are identified by integers `0..N-1`.
- Graph edges are undirected and have strictly positive integer weights.
- The partition file contains an owner map from each node id to exactly one rank.
- Cross-partition edges are treated as communication boundaries.

This ownership model mirrors a real distributed system more closely than forcing one graph node to equal one MPI process.

## Leader Election

The leader election algorithm is a FloodMax-style synchronous protocol.

- Each node starts with its own id as its current leader candidate.
- On each round, the current candidate is sent across every incident edge.
- A node keeps the maximum candidate it has seen.
- Convergence is reached when no candidate changes during a full round.

In the MPI runtime, owned nodes send candidate updates only across cross-rank edges and receive boundary updates through `MPI_Alltoallv`. Local same-rank neighbor interactions are handled in memory.

## Distributed Dijkstra

The shortest-path implementation uses a practical MPI baseline:

- each rank tracks tentative distances for its owned nodes
- each iteration proposes the locally best unsettled node
- all ranks participate in a global minimum selection
- the owner of the chosen node relaxes outgoing edges
- remote relaxations are delivered to neighbor owners through `MPI_Alltoallv`

This design is not fully asynchronous, but it is correct for positive edge weights and clearly exposes the impact of cross-partition messaging.

## Validation Strategy

The included automated tests check:

- graph generation invariants
- both partitioning strategies
- leader election convergence on a connected graph
- exact Dijkstra distances on a known weighted graph
- parser round-trip correctness

These tests exercise the same shared core logic that the runtime depends on.

## Experiments

### Experiment 1: Partition strategy affects boundary traffic

- Use the same generated graph.
- Create one contiguous partition and one round-robin partition.
- Run leader election and Dijkstra on both.

Expected trend: round-robin often increases edge cuts on locally structured graphs, which raises message counts and usually increases runtime.

### Experiment 2: Larger graphs increase total work

- Generate a second graph with more nodes and more extra edges.
- Keep the partition count fixed.
- Run leader election and Dijkstra again.

Expected trend: larger graphs usually increase total iterations or total communication volume, even when correctness remains unchanged.

## Observed MPI Results

The following commands were run on April 14, 2026 after installing Open MPI 5.0.9:

```bash
make
./graph_export --nodes 12 --extra-edges 10 --max-weight 20 --seed 20260414 --out outputs/graph_mpi.txt
./partition_graph --graph outputs/graph_mpi.txt --ranks 4 --strategy contiguous --out outputs/part_mpi.txt
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_mpi.txt --algo leader --rounds 20
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_mpi.txt --algo dijkstra --source 0
./partition_graph --graph outputs/graph_mpi.txt --ranks 4 --strategy round_robin --out outputs/part_rr.txt
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_rr.txt --algo leader --rounds 20
mpirun -n 4 ./ngs_mpi --graph outputs/graph_mpi.txt --part outputs/part_rr.txt --algo dijkstra --source 0
```

Results:

- Experiment 1, contiguous leader election: leader `9`, agreement `true`, `4` iterations, `104` messages, `416` bytes, `7.797 ms`
- Experiment 1, round-robin leader election: leader `9`, agreement `true`, `4` iterations, `120` messages, `480` bytes, `1.939 ms`
- Experiment 1, contiguous Dijkstra: source `0`, reachable `true`, `10` iterations, `26` messages, `312` bytes, `5.992 ms`
- Experiment 1, round-robin Dijkstra: source `0`, reachable `true`, `10` iterations, `30` messages, `360` bytes, `5.348 ms`
- Experiment 2, larger-graph contiguous leader election: leader `17`, agreement `true`, `4` iterations, `232` messages, `928` bytes, `0.470 ms`
- Experiment 2, larger-graph contiguous Dijkstra: source `0`, reachable `true`, `18` iterations, `58` messages, `696` bytes, `0.211 ms`

Interpretation:

- the round-robin partition increased boundary traffic compared with the contiguous partition
- Dijkstra also showed higher cross-partition message counts under round-robin ownership on the same graph
- the larger-graph experiment increased Dijkstra iterations from `10` to `18` and increased message volume substantially
- both partitions still converged to the same leader and identical shortest-path distances, which is the correctness result that matters most

## Reproduction Commands

```bash
make
./ngs_tests
./experiments/run_experiments.sh
./graph_export --nodes 12 --extra-edges 10 --max-weight 20 --seed 20260414 --out outputs/graph.txt
./partition_graph --graph outputs/graph.txt --ranks 4 --strategy contiguous --out outputs/part.txt
mpirun -n 4 ./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo leader --rounds 20
mpirun -n 4 ./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo dijkstra --source 0
```

If MPI is unavailable, the serial fallback runtime can still be used for sanity checks:

```bash
./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo leader --rounds 20
./ngs_mpi --graph outputs/graph.txt --part outputs/part.txt --algo dijkstra --source 0
```
