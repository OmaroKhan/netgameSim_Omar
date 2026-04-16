# Experiment Summary

## Experiment 1: Partition Strategy

Graph:

- nodes: 10
- extra edges: 8
- max weight: 15
- seed: 20260414
- ranks: 4

Results:

- contiguous leader election: `leader=9 agreed=true iterations=4 messages=104 bytes=416 runtime_ms=7.797`
- round-robin leader election: `leader=9 agreed=true iterations=4 messages=120 bytes=480 runtime_ms=1.939`
- contiguous Dijkstra: `source=0 reachable=true iterations=10 messages=26 bytes=312 runtime_ms=5.992`
- round-robin Dijkstra: `source=0 reachable=true iterations=10 messages=30 bytes=360 runtime_ms=5.348`

## Experiment 2: Graph Scale

Graph:

- nodes: 18
- extra edges: 20
- max weight: 20
- seed: 20260415
- ranks: 4
- strategy: contiguous

Results:

- leader election: `leader=17 agreed=true iterations=4 messages=232 bytes=928 runtime_ms=0.470`
- Dijkstra: `source=0 reachable=true iterations=18 messages=58 bytes=696 runtime_ms=0.211`
