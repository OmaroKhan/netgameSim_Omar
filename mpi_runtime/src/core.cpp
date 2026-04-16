#include "ngs/core.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace ngs {

namespace {

constexpr long long kInfinity = std::numeric_limits<long long>::max() / 4;

std::pair<int, int> ordered_edge(int a, int b) {
    return (a < b) ? std::make_pair(a, b) : std::make_pair(b, a);
}

void validate_graph(const Graph& graph) {
    if (graph.node_count <= 0) {
        throw std::runtime_error("graph must contain at least one node");
    }
    if (static_cast<int>(graph.adjacency.size()) != graph.node_count) {
        throw std::runtime_error("graph adjacency size does not match node count");
    }
    for (const Edge& edge : graph.edges) {
        if (edge.from < 0 || edge.from >= graph.node_count || edge.to < 0 || edge.to >= graph.node_count) {
            throw std::runtime_error("graph edge references node outside valid range");
        }
        if (edge.from == edge.to) {
            throw std::runtime_error("self-loops are not allowed in this graph format");
        }
        if (edge.weight <= 0) {
            throw std::runtime_error("all edge weights must be positive");
        }
    }
}

void validate_partition(const Graph& graph, const Partition& partition) {
    if (partition.rank_count <= 0) {
        throw std::runtime_error("partition rank count must be positive");
    }
    if (static_cast<int>(partition.owner_of.size()) != graph.node_count) {
        throw std::runtime_error("partition owner map length does not match graph node count");
    }
    for (int owner : partition.owner_of) {
        if (owner < 0 || owner >= partition.rank_count) {
            throw std::runtime_error("partition owner value is outside valid rank range");
        }
    }
}

}  // namespace

Graph make_graph(int node_count, const std::vector<Edge>& edges, std::uint64_t seed) {
    Graph graph;
    graph.node_count = node_count;
    graph.seed = seed;
    graph.edges = edges;
    graph.adjacency.assign(node_count, {});

    for (const Edge& edge : edges) {
        graph.adjacency[edge.from].push_back({edge.to, edge.weight});
        graph.adjacency[edge.to].push_back({edge.from, edge.weight});
    }

    validate_graph(graph);
    return graph;
}

Graph generate_connected_weighted_graph(int node_count, int extra_edges, int max_weight, std::uint64_t seed) {
    if (node_count <= 0) {
        throw std::runtime_error("node count must be positive");
    }
    if (max_weight <= 0) {
        throw std::runtime_error("max weight must be positive");
    }

    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<int> weight_dist(1, max_weight);
    std::vector<Edge> edges;
    std::set<std::pair<int, int>> used_edges;

    for (int node = 1; node < node_count; ++node) {
        std::uniform_int_distribution<int> parent_dist(0, node - 1);
        const int parent = parent_dist(rng);
        used_edges.insert(ordered_edge(node, parent));
        edges.push_back({node, parent, weight_dist(rng)});
    }

    const int max_edges = node_count * (node_count - 1) / 2;
    const int target_edges = std::min(max_edges, static_cast<int>(edges.size()) + std::max(0, extra_edges));
    std::uniform_int_distribution<int> node_dist(0, node_count - 1);

    while (static_cast<int>(edges.size()) < target_edges) {
        const int a = node_dist(rng);
        const int b = node_dist(rng);
        if (a == b) {
            continue;
        }
        const auto key = ordered_edge(a, b);
        if (used_edges.count(key) != 0U) {
            continue;
        }
        used_edges.insert(key);
        edges.push_back({key.first, key.second, weight_dist(rng)});
    }

    return make_graph(node_count, edges, seed);
}

Partition partition_graph(const Graph& graph, int rank_count, const std::string& strategy) {
    if (rank_count <= 0) {
        throw std::runtime_error("rank count must be positive");
    }

    Partition partition;
    partition.rank_count = rank_count;
    partition.owner_of.assign(graph.node_count, 0);

    if (strategy == "round_robin") {
        for (int node = 0; node < graph.node_count; ++node) {
            partition.owner_of[node] = node % rank_count;
        }
    } else if (strategy == "contiguous") {
        const int base = graph.node_count / rank_count;
        const int remainder = graph.node_count % rank_count;
        int start = 0;
        for (int rank = 0; rank < rank_count; ++rank) {
            const int width = base + (rank < remainder ? 1 : 0);
            for (int node = start; node < start + width; ++node) {
                partition.owner_of[node] = rank;
            }
            start += width;
        }
    } else {
        throw std::runtime_error("unsupported partition strategy: " + strategy);
    }

    validate_partition(graph, partition);
    return partition;
}

void write_graph(const Graph& graph, const std::string& path) {
    validate_graph(graph);

    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("failed to open graph output file: " + path);
    }

    out << "seed " << graph.seed << "\n";
    out << "nodes " << graph.node_count << "\n";
    for (const Edge& edge : graph.edges) {
        out << "edge " << edge.from << ' ' << edge.to << ' ' << edge.weight << "\n";
    }
}

Graph read_graph(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("failed to open graph input file: " + path);
    }

    std::string line;
    int node_count = -1;
    std::uint64_t seed = 0;
    std::vector<Edge> edges;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream parser(line);
        std::string kind;
        parser >> kind;
        if (kind == "seed") {
            parser >> seed;
        } else if (kind == "nodes") {
            parser >> node_count;
        } else if (kind == "edge") {
            Edge edge;
            parser >> edge.from >> edge.to >> edge.weight;
            edges.push_back(edge);
        } else {
            throw std::runtime_error("unknown graph record: " + kind);
        }
    }

    if (node_count <= 0) {
        throw std::runtime_error("graph file is missing a valid nodes record");
    }

    return make_graph(node_count, edges, seed);
}

void write_partition(const Partition& partition, const std::string& path) {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("failed to open partition output file: " + path);
    }

    out << "ranks " << partition.rank_count << "\n";
    for (int node = 0; node < static_cast<int>(partition.owner_of.size()); ++node) {
        out << "owner " << node << ' ' << partition.owner_of[node] << "\n";
    }
}

Partition read_partition(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("failed to open partition input file: " + path);
    }

    std::string line;
    int rank_count = -1;
    std::vector<int> owner_of;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream parser(line);
        std::string kind;
        parser >> kind;
        if (kind == "ranks") {
            parser >> rank_count;
        } else if (kind == "owner") {
            int node = 0;
            int owner = 0;
            parser >> node >> owner;
            if (node < 0) {
                throw std::runtime_error("owner record contains a negative node id");
            }
            if (node >= static_cast<int>(owner_of.size())) {
                owner_of.resize(node + 1, -1);
            }
            owner_of[node] = owner;
        } else {
            throw std::runtime_error("unknown partition record: " + kind);
        }
    }

    if (rank_count <= 0) {
        throw std::runtime_error("partition file is missing a valid ranks record");
    }
    if (owner_of.empty()) {
        throw std::runtime_error("partition file does not contain any owner records");
    }
    for (int owner : owner_of) {
        if (owner < 0) {
            throw std::runtime_error("partition file is missing at least one owner record");
        }
    }

    Partition partition;
    partition.rank_count = rank_count;
    partition.owner_of = std::move(owner_of);
    return partition;
}

LeaderElectionResult run_leader_election_serial(const Graph& graph, const Partition& partition, int max_rounds) {
    validate_graph(graph);
    validate_partition(graph, partition);

    const auto start = std::chrono::steady_clock::now();
    std::vector<int> current(graph.node_count, 0);
    for (int node = 0; node < graph.node_count; ++node) {
        current[node] = node;
    }

    LeaderElectionResult result;
    const int round_limit = (max_rounds > 0) ? max_rounds : graph.node_count;

    for (int round = 0; round < round_limit; ++round) {
        bool changed = false;
        std::vector<int> next = current;

        for (int node = 0; node < graph.node_count; ++node) {
            for (const auto& [neighbor, ignored_weight] : graph.adjacency[node]) {
                (void)ignored_weight;
                next[node] = std::max(next[node], current[neighbor]);
                if (partition.owner_of[node] != partition.owner_of[neighbor]) {
                    result.metrics.messages_sent += 1;
                    result.metrics.bytes_sent += sizeof(int);
                }
            }
            changed = changed || (next[node] != current[node]);
        }

        current.swap(next);
        result.metrics.iterations += 1;

        if (!changed) {
            break;
        }
    }

    result.final_candidates = current;
    result.leader_id = *std::max_element(current.begin(), current.end());
    result.agreed = std::all_of(current.begin(), current.end(), [&](int candidate) {
        return candidate == result.leader_id;
    });

    const auto end = std::chrono::steady_clock::now();
    result.metrics.runtime_ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    return result;
}

DijkstraResult run_distributed_dijkstra_serial(const Graph& graph, const Partition& partition, int source) {
    validate_graph(graph);
    validate_partition(graph, partition);
    if (source < 0 || source >= graph.node_count) {
        throw std::runtime_error("source node is outside the graph");
    }

    const auto start = std::chrono::steady_clock::now();
    DijkstraResult result;
    result.distances.assign(graph.node_count, kInfinity);
    std::vector<bool> settled(graph.node_count, false);
    result.distances[source] = 0;

    for (;;) {
        int best_node = -1;
        long long best_distance = kInfinity;
        for (int node = 0; node < graph.node_count; ++node) {
            if (!settled[node] && result.distances[node] < best_distance) {
                best_distance = result.distances[node];
                best_node = node;
            }
        }

        if (best_node == -1) {
            break;
        }

        settled[best_node] = true;
        result.metrics.iterations += 1;
        for (const auto& [neighbor, weight] : graph.adjacency[best_node]) {
            if (settled[neighbor]) {
                continue;
            }
            const long long candidate = result.distances[best_node] + weight;
            if (candidate < result.distances[neighbor]) {
                if (partition.owner_of[best_node] != partition.owner_of[neighbor]) {
                    result.metrics.messages_sent += 1;
                    result.metrics.bytes_sent += sizeof(int) + sizeof(long long);
                }
                result.distances[neighbor] = candidate;
            }
        }
    }

    result.reachable = std::all_of(result.distances.begin(), result.distances.end(), [](long long distance) {
        return distance < kInfinity;
    });

    const auto end = std::chrono::steady_clock::now();
    result.metrics.runtime_ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    return result;
}

std::string metrics_to_string(const Metrics& metrics) {
    std::ostringstream out;
    out << "iterations=" << metrics.iterations
        << " messages=" << metrics.messages_sent
        << " bytes=" << metrics.bytes_sent
        << " runtime_ms=" << std::fixed << std::setprecision(3) << metrics.runtime_ms;
    return out.str();
}

std::string distances_to_string(const std::vector<long long>& distances) {
    std::ostringstream out;
    for (std::size_t i = 0; i < distances.size(); ++i) {
        if (i != 0U) {
            out << ' ';
        }
        out << i << ':';
        if (distances[i] >= kInfinity) {
            out << "INF";
        } else {
            out << distances[i];
        }
    }
    return out.str();
}

}  // namespace ngs
