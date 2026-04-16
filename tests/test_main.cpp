#include "ngs/core.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

ngs::Graph sample_graph() {
    return ngs::make_graph(
        5,
        {
            {0, 1, 4},
            {1, 2, 1},
            {0, 3, 2},
            {3, 4, 7},
            {2, 4, 3},
            {1, 3, 5},
        },
        17
    );
}

void test_generator_builds_connected_graph() {
    const ngs::Graph graph = ngs::generate_connected_weighted_graph(8, 5, 9, 1234);
    expect(graph.node_count == 8, "graph generator should preserve node count");
    expect(static_cast<int>(graph.edges.size()) >= 7, "graph generator should create a spanning tree");
    for (const auto& edge : graph.edges) {
        expect(edge.weight > 0, "generated graph weights must be positive");
    }
}

void test_contiguous_partition_assigns_every_node() {
    const ngs::Graph graph = sample_graph();
    const ngs::Partition partition = ngs::partition_graph(graph, 3, "contiguous");
    expect(partition.rank_count == 3, "partition rank count should match request");
    expect(static_cast<int>(partition.owner_of.size()) == graph.node_count, "partition should own every node");
    for (int owner : partition.owner_of) {
        expect(owner >= 0 && owner < 3, "partition owner should be inside rank bounds");
    }
}

void test_round_robin_partition_assigns_expected_pattern() {
    const ngs::Graph graph = sample_graph();
    const ngs::Partition partition = ngs::partition_graph(graph, 2, "round_robin");
    expect(partition.owner_of[0] == 0, "node 0 should stay on rank 0");
    expect(partition.owner_of[1] == 1, "node 1 should move to rank 1");
    expect(partition.owner_of[2] == 0, "node 2 should wrap back to rank 0");
    expect(partition.owner_of[3] == 1, "node 3 should wrap back to rank 1");
}

void test_leader_election_converges_to_maximum_id() {
    const ngs::Graph graph = sample_graph();
    const ngs::Partition partition = ngs::partition_graph(graph, 2, "round_robin");
    const ngs::LeaderElectionResult result = ngs::run_leader_election_serial(graph, partition, 10);
    expect(result.agreed, "leader election should converge on a connected graph");
    expect(result.leader_id == 4, "leader election should select the maximum node id");
}

void test_dijkstra_distances_match_expected_values() {
    const ngs::Graph graph = sample_graph();
    const ngs::Partition partition = ngs::partition_graph(graph, 2, "contiguous");
    const ngs::DijkstraResult result = ngs::run_distributed_dijkstra_serial(graph, partition, 0);
    const std::vector<long long> expected = {0, 4, 5, 2, 8};
    expect(result.reachable, "all sample nodes should be reachable");
    expect(result.distances == expected, "distributed dijkstra distances should match expected result");
}

void test_graph_and_partition_round_trip() {
    const ngs::Graph graph = sample_graph();
    const ngs::Partition partition = ngs::partition_graph(graph, 2, "contiguous");
    const std::string graph_path = "/tmp/ngs_graph_test.txt";
    const std::string part_path = "/tmp/ngs_part_test.txt";

    ngs::write_graph(graph, graph_path);
    ngs::write_partition(partition, part_path);

    const ngs::Graph loaded_graph = ngs::read_graph(graph_path);
    const ngs::Partition loaded_partition = ngs::read_partition(part_path);

    expect(loaded_graph.node_count == graph.node_count, "graph round trip should preserve node count");
    expect(loaded_graph.edges.size() == graph.edges.size(), "graph round trip should preserve edge count");
    expect(loaded_partition.owner_of == partition.owner_of, "partition round trip should preserve ownership map");

    std::remove(graph_path.c_str());
    std::remove(part_path.c_str());
}

}  // namespace

int main() {
    try {
        test_generator_builds_connected_graph();
        test_contiguous_partition_assigns_every_node();
        test_round_robin_partition_assigns_expected_pattern();
        test_leader_election_converges_to_maximum_id();
        test_dijkstra_distances_match_expected_values();
        test_graph_and_partition_round_trip();
        std::cout << "All tests passed.\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Test failure: " << ex.what() << '\n';
        return 1;
    }
}
