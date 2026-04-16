# Experiments

This directory contains a reproducible experiment workflow for the course project.

## Included experiments

1. `partition_strategy`
   Compares contiguous and round-robin partitioning on the same generated graph.
2. `graph_scale`
   Uses a larger graph to show how iterations, messages, and runtime change as graph size and edge count increase.

## How to run

```bash
make
./experiments/run_experiments.sh
```

Logs and generated inputs are written to `outputs/experiments/`.
