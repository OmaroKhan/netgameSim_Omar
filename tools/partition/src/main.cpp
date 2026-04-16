#include "ngs/core.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void usage() {
    std::cerr << "Usage: ./partition_graph --graph FILE --ranks N --strategy contiguous|round_robin --out FILE\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        std::string graph_path;
        std::string strategy = "contiguous";
        std::string out_path;
        int ranks = -1;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--graph" && i + 1 < argc) {
                graph_path = argv[++i];
            } else if (arg == "--ranks" && i + 1 < argc) {
                ranks = std::stoi(argv[++i]);
            } else if (arg == "--strategy" && i + 1 < argc) {
                strategy = argv[++i];
            } else if (arg == "--out" && i + 1 < argc) {
                out_path = argv[++i];
            } else {
                usage();
                return 1;
            }
        }

        if (graph_path.empty() || out_path.empty() || ranks <= 0) {
            usage();
            return 1;
        }

        const ngs::Graph graph = ngs::read_graph(graph_path);
        const ngs::Partition partition = ngs::partition_graph(graph, ranks, strategy);
        ngs::write_partition(partition, out_path);

        std::cout << "partition_written path=" << out_path
                  << " ranks=" << partition.rank_count
                  << " nodes=" << partition.owner_of.size()
                  << " strategy=" << strategy << '\n';
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "partition_graph error: " << ex.what() << '\n';
        return 1;
    }
}
