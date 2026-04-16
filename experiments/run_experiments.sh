#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
output_dir="$repo_root/outputs/experiments"

mkdir -p "$output_dir"

run_graph_case() {
  local config_path="$1"
  local label="$2"
  local graph_path="$output_dir/${label}_graph.txt"
  local contiguous_path="$output_dir/${label}_contiguous.txt"
  local round_robin_path="$output_dir/${label}_round_robin.txt"
  local leader_log="$output_dir/${label}_leader_contiguous.log"
  local dijkstra_log="$output_dir/${label}_dijkstra_contiguous.log"

  "$repo_root/tools/graph_export/run.sh" "$config_path" "$graph_path"
  "$repo_root/tools/partition/run.sh" "$graph_path" --ranks 4 --strategy contiguous --out "$contiguous_path"
  "$repo_root/tools/partition/run.sh" "$graph_path" --ranks 4 --strategy round_robin --out "$round_robin_path"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$contiguous_path" --algo leader --rounds 40 > "$leader_log"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$contiguous_path" --algo dijkstra --source 0 > "$dijkstra_log"
}

run_partition_case() {
  local config_path="$1"
  local label="$2"
  local graph_path="$output_dir/${label}_graph.txt"
  local contiguous_path="$output_dir/${label}_contiguous.txt"
  local round_robin_path="$output_dir/${label}_round_robin.txt"

  "$repo_root/tools/graph_export/run.sh" "$config_path" "$graph_path"
  "$repo_root/tools/partition/run.sh" "$graph_path" --ranks 4 --strategy contiguous --out "$contiguous_path"
  "$repo_root/tools/partition/run.sh" "$graph_path" --ranks 4 --strategy round_robin --out "$round_robin_path"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$contiguous_path" --algo leader --rounds 40 > "$output_dir/${label}_leader_contiguous.log"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$round_robin_path" --algo leader --rounds 40 > "$output_dir/${label}_leader_round_robin.log"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$contiguous_path" --algo dijkstra --source 0 > "$output_dir/${label}_dijkstra_contiguous.log"
  mpirun -n 4 "$repo_root/ngs_mpi" --graph "$graph_path" --part "$round_robin_path" --algo dijkstra --source 0 > "$output_dir/${label}_dijkstra_round_robin.log"
}

run_partition_case "$repo_root/configs/small.conf" "partition_strategy"
run_graph_case "$repo_root/configs/medium.conf" "graph_scale"

echo "Experiment outputs written to $output_dir"
