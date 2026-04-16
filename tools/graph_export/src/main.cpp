#include "ngs/core.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void usage() {
    std::cerr << "Usage: ./graph_export --nodes N --extra-edges E --max-weight W --seed S --out FILE\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        int nodes = -1;
        int extra_edges = 0;
        int max_weight = 20;
        std::uint64_t seed = 0;
        std::string out_path;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--nodes" && i + 1 < argc) {
                nodes = std::stoi(argv[++i]);
            } else if (arg == "--extra-edges" && i + 1 < argc) {
                extra_edges = std::stoi(argv[++i]);
            } else if (arg == "--max-weight" && i + 1 < argc) {
                max_weight = std::stoi(argv[++i]);
            } else if (arg == "--seed" && i + 1 < argc) {
                seed = static_cast<std::uint64_t>(std::stoull(argv[++i]));
            } else if (arg == "--out" && i + 1 < argc) {
                out_path = argv[++i];
            } else {
                usage();
                return 1;
            }
        }

        if (nodes <= 0 || out_path.empty()) {
            usage();
            return 1;
        }

        const ngs::Graph graph = ngs::generate_connected_weighted_graph(nodes, extra_edges, max_weight, seed);
        ngs::write_graph(graph, out_path);

        std::cout << "graph_written path=" << out_path
                  << " nodes=" << graph.node_count
                  << " edges=" << graph.edges.size()
                  << " seed=" << graph.seed << '\n';
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "graph_export error: " << ex.what() << '\n';
        return 1;
    }
}
