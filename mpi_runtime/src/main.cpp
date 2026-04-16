#include "ngs/core.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef NGS_ENABLE_MPI
#include <mpi.h>
#endif

namespace {

constexpr long long kInfinity = std::numeric_limits<long long>::max() / 4;

void usage() {
    std::cerr << "Usage: ./ngs_mpi --graph FILE --part FILE --algo leader|dijkstra [--source NODE] [--rounds N]\n";
}

ngs::RuntimeOptions parse_args(int argc, char** argv) {
    ngs::RuntimeOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--graph" && i + 1 < argc) {
            options.graph_path = argv[++i];
        } else if (arg == "--part" && i + 1 < argc) {
            options.partition_path = argv[++i];
        } else if (arg == "--algo" && i + 1 < argc) {
            options.algorithm = argv[++i];
        } else if (arg == "--source" && i + 1 < argc) {
            options.source = std::stoi(argv[++i]);
        } else if (arg == "--rounds" && i + 1 < argc) {
            options.rounds = std::stoi(argv[++i]);
        } else {
            usage();
            throw std::runtime_error("invalid runtime arguments");
        }
    }

    if (options.graph_path.empty() || options.partition_path.empty() || options.algorithm.empty()) {
        usage();
        throw std::runtime_error("missing required runtime arguments");
    }
    if (options.algorithm != "leader" && options.algorithm != "dijkstra") {
        throw std::runtime_error("algorithm must be either leader or dijkstra");
    }
    return options;
}

#ifdef NGS_ENABLE_MPI

ngs::LeaderElectionResult run_leader_mpi(const ngs::Graph& graph, const ngs::Partition& partition, int rounds) {
    int rank = 0;
    int world_size = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &world_size);
    if (world_size != partition.rank_count) {
        throw std::runtime_error("MPI world size must match partition rank count");
    }

    std::vector<int> owned_nodes;
    std::vector<int> candidate(graph.node_count, -1);
    for (int node = 0; node < graph.node_count; ++node) {
        if (partition.owner_of[node] == rank) {
            owned_nodes.push_back(node);
            candidate[node] = node;
        }
    }

    ngs::LeaderElectionResult result;
    const double start = MPI_Wtime();
    const int round_limit = (rounds > 0) ? rounds : graph.node_count;

    for (int round = 0; round < round_limit; ++round) {
        std::vector<std::vector<int>> send_payload(world_size);
        for (int node : owned_nodes) {
            for (const auto& [neighbor, ignored_weight] : graph.adjacency[node]) {
                (void)ignored_weight;
                const int owner = partition.owner_of[neighbor];
                if (owner != rank) {
                    send_payload[owner].push_back(neighbor);
                    send_payload[owner].push_back(candidate[node]);
                }
            }
        }

        std::vector<int> send_counts(world_size, 0);
        std::vector<int> recv_counts(world_size, 0);
        for (int peer = 0; peer < world_size; ++peer) {
            send_counts[peer] = static_cast<int>(send_payload[peer].size());
        }
        MPI_Alltoall(send_counts.data(), 1, MPI_INT, recv_counts.data(), 1, MPI_INT, MPI_COMM_WORLD);

        std::vector<int> send_displs(world_size, 0);
        std::vector<int> recv_displs(world_size, 0);
        int send_total = 0;
        int recv_total = 0;
        for (int peer = 0; peer < world_size; ++peer) {
            send_displs[peer] = send_total;
            recv_displs[peer] = recv_total;
            send_total += send_counts[peer];
            recv_total += recv_counts[peer];
        }

        std::vector<int> send_buffer(send_total, 0);
        for (int peer = 0; peer < world_size; ++peer) {
            std::copy(send_payload[peer].begin(), send_payload[peer].end(), send_buffer.begin() + send_displs[peer]);
        }
        std::vector<int> recv_buffer(recv_total, 0);
        MPI_Alltoallv(
            send_buffer.data(),
            send_counts.data(),
            send_displs.data(),
            MPI_INT,
            recv_buffer.data(),
            recv_counts.data(),
            recv_displs.data(),
            MPI_INT,
            MPI_COMM_WORLD
        );

        std::map<int, int> remote_max;
        for (int i = 0; i + 1 < recv_total; i += 2) {
            const int target_node = recv_buffer[i];
            const int proposed_candidate = recv_buffer[i + 1];
            auto found = remote_max.find(target_node);
            if (found == remote_max.end()) {
                remote_max[target_node] = proposed_candidate;
            } else {
                found->second = std::max(found->second, proposed_candidate);
            }
        }

        bool changed = false;
        for (int node : owned_nodes) {
            int next_candidate = candidate[node];
            for (const auto& [neighbor, ignored_weight] : graph.adjacency[node]) {
                (void)ignored_weight;
                if (partition.owner_of[neighbor] == rank) {
                    next_candidate = std::max(next_candidate, candidate[neighbor]);
                }
            }
            auto remote = remote_max.find(node);
            if (remote != remote_max.end()) {
                next_candidate = std::max(next_candidate, remote->second);
            }
            if (next_candidate != candidate[node]) {
                changed = true;
                candidate[node] = next_candidate;
            }
        }

        int local_messages = send_total / 2;
        int global_messages = 0;
        MPI_Allreduce(&local_messages, &global_messages, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
        result.metrics.messages_sent += static_cast<std::size_t>(global_messages);
        result.metrics.bytes_sent += static_cast<std::size_t>(global_messages) * sizeof(int);
        result.metrics.iterations += 1;

        int local_changed = changed ? 1 : 0;
        int global_changed = 0;
        MPI_Allreduce(&local_changed, &global_changed, 1, MPI_INT, MPI_LOR, MPI_COMM_WORLD);
        if (global_changed == 0) {
            break;
        }
    }

    int local_min = std::numeric_limits<int>::max();
    int local_max = std::numeric_limits<int>::min();
    for (int node : owned_nodes) {
        local_min = std::min(local_min, candidate[node]);
        local_max = std::max(local_max, candidate[node]);
    }

    int global_min = 0;
    int global_max = 0;
    MPI_Allreduce(&local_min, &global_min, 1, MPI_INT, MPI_MIN, MPI_COMM_WORLD);
    MPI_Allreduce(&local_max, &global_max, 1, MPI_INT, MPI_MAX, MPI_COMM_WORLD);

    std::vector<int> packed_local;
    for (int node : owned_nodes) {
        packed_local.push_back(node);
        packed_local.push_back(candidate[node]);
    }
    int local_count = static_cast<int>(packed_local.size());
    std::vector<int> counts(world_size, 0);
    MPI_Gather(&local_count, 1, MPI_INT, counts.data(), 1, MPI_INT, 0, MPI_COMM_WORLD);

    std::vector<int> displs(world_size, 0);
    int total = 0;
    if (rank == 0) {
        for (int peer = 0; peer < world_size; ++peer) {
            displs[peer] = total;
            total += counts[peer];
        }
    }
    std::vector<int> packed_all(rank == 0 ? total : 0, 0);
    MPI_Gatherv(
        packed_local.data(),
        local_count,
        MPI_INT,
        packed_all.data(),
        counts.data(),
        displs.data(),
        MPI_INT,
        0,
        MPI_COMM_WORLD
    );

    result.leader_id = global_max;
    result.agreed = (global_min == global_max);
    result.metrics.runtime_ms = (MPI_Wtime() - start) * 1000.0;

    if (rank == 0) {
        result.final_candidates.assign(graph.node_count, -1);
        for (int i = 0; i + 1 < total; i += 2) {
            result.final_candidates[packed_all[i]] = packed_all[i + 1];
        }
    }
    return result;
}

ngs::DijkstraResult run_dijkstra_mpi(const ngs::Graph& graph, const ngs::Partition& partition, int source) {
    int rank = 0;
    int world_size = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &world_size);
    if (world_size != partition.rank_count) {
        throw std::runtime_error("MPI world size must match partition rank count");
    }
    if (source < 0 || source >= graph.node_count) {
        throw std::runtime_error("source node is outside the graph");
    }

    std::vector<int> owned_nodes;
    std::vector<long long> distance(graph.node_count, kInfinity);
    std::vector<char> settled(graph.node_count, 0);
    for (int node = 0; node < graph.node_count; ++node) {
        if (partition.owner_of[node] == rank) {
            owned_nodes.push_back(node);
        }
    }
    if (partition.owner_of[source] == rank) {
        distance[source] = 0;
    }

    ngs::DijkstraResult result;
    const double start = MPI_Wtime();

    for (;;) {
        long long local_best_distance = kInfinity;
        long long local_best_node = -1;
        for (int node : owned_nodes) {
            if (!settled[node] && distance[node] < local_best_distance) {
                local_best_distance = distance[node];
                local_best_node = node;
            }
        }

        std::vector<long long> gathered(world_size * 2, 0);
        long long proposal[2] = {local_best_distance, local_best_node};
        MPI_Allgather(proposal, 2, MPI_LONG_LONG, gathered.data(), 2, MPI_LONG_LONG, MPI_COMM_WORLD);

        long long best_distance = kInfinity;
        int best_node = -1;
        for (int peer = 0; peer < world_size; ++peer) {
            const long long proposed_distance = gathered[peer * 2];
            const long long proposed_node = gathered[peer * 2 + 1];
            if (proposed_node >= 0 &&
                (proposed_distance < best_distance ||
                 (proposed_distance == best_distance && proposed_node < best_node))) {
                best_distance = proposed_distance;
                best_node = static_cast<int>(proposed_node);
            }
        }

        if (best_node < 0 || best_distance >= kInfinity) {
            break;
        }

        if (partition.owner_of[best_node] == rank) {
            settled[best_node] = 1;
        }

        std::vector<std::vector<long long>> send_payload(world_size);
        if (partition.owner_of[best_node] == rank) {
            for (const auto& [neighbor, weight] : graph.adjacency[best_node]) {
                if (settled[neighbor]) {
                    continue;
                }
                const long long candidate = best_distance + weight;
                if (partition.owner_of[neighbor] == rank) {
                    distance[neighbor] = std::min(distance[neighbor], candidate);
                } else {
                    const int owner = partition.owner_of[neighbor];
                    send_payload[owner].push_back(neighbor);
                    send_payload[owner].push_back(candidate);
                }
            }
        }

        std::vector<int> send_counts(world_size, 0);
        std::vector<int> recv_counts(world_size, 0);
        for (int peer = 0; peer < world_size; ++peer) {
            send_counts[peer] = static_cast<int>(send_payload[peer].size());
        }
        MPI_Alltoall(send_counts.data(), 1, MPI_INT, recv_counts.data(), 1, MPI_INT, MPI_COMM_WORLD);

        std::vector<int> send_displs(world_size, 0);
        std::vector<int> recv_displs(world_size, 0);
        int send_total = 0;
        int recv_total = 0;
        for (int peer = 0; peer < world_size; ++peer) {
            send_displs[peer] = send_total;
            recv_displs[peer] = recv_total;
            send_total += send_counts[peer];
            recv_total += recv_counts[peer];
        }

        std::vector<long long> send_buffer(send_total, 0);
        for (int peer = 0; peer < world_size; ++peer) {
            std::copy(send_payload[peer].begin(), send_payload[peer].end(), send_buffer.begin() + send_displs[peer]);
        }
        std::vector<long long> recv_buffer(recv_total, 0);
        MPI_Alltoallv(
            send_buffer.data(),
            send_counts.data(),
            send_displs.data(),
            MPI_LONG_LONG,
            recv_buffer.data(),
            recv_counts.data(),
            recv_displs.data(),
            MPI_LONG_LONG,
            MPI_COMM_WORLD
        );

        for (int i = 0; i + 1 < recv_total; i += 2) {
            const int node = static_cast<int>(recv_buffer[i]);
            const long long candidate = recv_buffer[i + 1];
            distance[node] = std::min(distance[node], candidate);
        }

        int local_messages = send_total / 2;
        int global_messages = 0;
        MPI_Allreduce(&local_messages, &global_messages, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
        result.metrics.messages_sent += static_cast<std::size_t>(global_messages);
        result.metrics.bytes_sent += static_cast<std::size_t>(global_messages) * (sizeof(int) + sizeof(long long));
        result.metrics.iterations += 1;
    }

    std::vector<long long> packed_local;
    for (int node : owned_nodes) {
        packed_local.push_back(node);
        packed_local.push_back(distance[node]);
    }
    int local_count = static_cast<int>(packed_local.size());
    std::vector<int> counts(world_size, 0);
    MPI_Gather(&local_count, 1, MPI_INT, counts.data(), 1, MPI_INT, 0, MPI_COMM_WORLD);

    std::vector<int> displs(world_size, 0);
    int total = 0;
    if (rank == 0) {
        for (int peer = 0; peer < world_size; ++peer) {
            displs[peer] = total;
            total += counts[peer];
        }
    }

    std::vector<long long> packed_all(rank == 0 ? total : 0, 0);
    MPI_Gatherv(
        packed_local.data(),
        local_count,
        MPI_LONG_LONG,
        packed_all.data(),
        counts.data(),
        displs.data(),
        MPI_LONG_LONG,
        0,
        MPI_COMM_WORLD
    );

    result.metrics.runtime_ms = (MPI_Wtime() - start) * 1000.0;

    if (rank == 0) {
        result.distances.assign(graph.node_count, kInfinity);
        for (int i = 0; i + 1 < total; i += 2) {
            result.distances[static_cast<int>(packed_all[i])] = packed_all[i + 1];
        }
        result.reachable = std::all_of(result.distances.begin(), result.distances.end(), [](long long d) {
            return d < kInfinity;
        });
    }
    return result;
}

#endif

}  // namespace

int main(int argc, char** argv) {
    try {
#ifdef NGS_ENABLE_MPI
        MPI_Init(&argc, &argv);
        int rank = 0;
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
#else
#endif

        const ngs::RuntimeOptions options = parse_args(argc, argv);
        const ngs::Graph graph = ngs::read_graph(options.graph_path);
        const ngs::Partition partition = ngs::read_partition(options.partition_path);

        if (options.algorithm == "leader") {
#ifdef NGS_ENABLE_MPI
            ngs::LeaderElectionResult result = run_leader_mpi(graph, partition, options.rounds);
            if (rank == 0) {
                std::cout << "leader=" << result.leader_id
                          << " agreed=" << (result.agreed ? "true" : "false")
                          << " " << ngs::metrics_to_string(result.metrics) << '\n';
            }
#else
            ngs::LeaderElectionResult result = ngs::run_leader_election_serial(graph, partition, options.rounds);
            std::cout << "leader=" << result.leader_id
                      << " agreed=" << (result.agreed ? "true" : "false")
                      << " " << ngs::metrics_to_string(result.metrics) << '\n';
#endif
        } else {
#ifdef NGS_ENABLE_MPI
            ngs::DijkstraResult result = run_dijkstra_mpi(graph, partition, options.source);
            if (rank == 0) {
                std::cout << "source=" << options.source
                          << " reachable=" << (result.reachable ? "true" : "false")
                          << " " << ngs::metrics_to_string(result.metrics) << '\n';
                std::cout << "distances " << ngs::distances_to_string(result.distances) << '\n';
            }
#else
            ngs::DijkstraResult result = ngs::run_distributed_dijkstra_serial(graph, partition, options.source);
            std::cout << "source=" << options.source
                      << " reachable=" << (result.reachable ? "true" : "false")
                      << " " << ngs::metrics_to_string(result.metrics) << '\n';
            std::cout << "distances " << ngs::distances_to_string(result.distances) << '\n';
#endif
        }

#ifdef NGS_ENABLE_MPI
        MPI_Finalize();
#endif
        return 0;
    } catch (const std::exception& ex) {
#ifdef NGS_ENABLE_MPI
        int initialized = 0;
        MPI_Initialized(&initialized);
        if (initialized) {
            int rank = 0;
            MPI_Comm_rank(MPI_COMM_WORLD, &rank);
            if (rank == 0) {
                std::cerr << "ngs_mpi error: " << ex.what() << '\n';
            }
            MPI_Finalize();
        } else {
            std::cerr << "ngs_mpi error: " << ex.what() << '\n';
        }
#else
        std::cerr << "ngs_mpi error: " << ex.what() << '\n';
#endif
        return 1;
    }
}
