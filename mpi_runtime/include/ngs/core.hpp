#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ngs {

struct Edge {
    int from = 0;
    int to = 0;
    int weight = 0;
};

struct Graph {
    int node_count = 0;
    std::uint64_t seed = 0;
    std::vector<Edge> edges;
    std::vector<std::vector<std::pair<int, int>>> adjacency;
};

struct Partition {
    int rank_count = 0;
    std::vector<int> owner_of;
};

struct Metrics {
    std::size_t messages_sent = 0;
    std::size_t bytes_sent = 0;
    int iterations = 0;
    double runtime_ms = 0.0;
};

struct LeaderElectionResult {
    int leader_id = -1;
    bool agreed = false;
    std::vector<int> final_candidates;
    Metrics metrics;
};

struct DijkstraResult {
    std::vector<long long> distances;
    bool reachable = true;
    Metrics metrics;
};

struct RuntimeOptions {
    std::string graph_path;
    std::string partition_path;
    std::string algorithm;
    int source = 0;
    int rounds = -1;
};

Graph make_graph(int node_count, const std::vector<Edge>& edges, std::uint64_t seed);
Graph generate_connected_weighted_graph(int node_count, int extra_edges, int max_weight, std::uint64_t seed);
Partition partition_graph(const Graph& graph, int rank_count, const std::string& strategy);

void write_graph(const Graph& graph, const std::string& path);
Graph read_graph(const std::string& path);
void write_partition(const Partition& partition, const std::string& path);
Partition read_partition(const std::string& path);

LeaderElectionResult run_leader_election_serial(const Graph& graph, const Partition& partition, int max_rounds);
DijkstraResult run_distributed_dijkstra_serial(const Graph& graph, const Partition& partition, int source);

std::string metrics_to_string(const Metrics& metrics);
std::string distances_to_string(const std::vector<long long>& distances);

}  // namespace ngs
