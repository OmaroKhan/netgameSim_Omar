# NetGameSim Integration Note

The assignment references the upstream NetGameSim project as the graph-generation source:

- Repository: https://github.com/0x1DOCD00D/NetGameSim
- Walkthrough video: https://www.youtube.com/watch?v=6fdazJBkdjA&t=2658s

This submission keeps a dedicated `netgamesim/` directory so the repository layout matches the project brief and so the upstream dependency has a clear home.

If network access is available on the grading machine, the upstream repository can be populated with:

```bash
git clone https://github.com/0x1DOCD00D/NetGameSim.git netgamesim
```

The local course-project pipeline remains runnable without that checkout because the graph exporter in this repo already enforces the required graph properties for the algorithms:

- connected graph generation
- contiguous integer node IDs
- positive edge weights
- seed capture for replay
