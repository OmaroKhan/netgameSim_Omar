#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 4 ]]; then
  echo "Usage: $0 GRAPH --ranks N [--strategy contiguous|round_robin] --out FILE" >&2
  exit 1
fi

repo_root="$(cd "$(dirname "$0")/../.." && pwd)"
graph_path="$1"
shift

"$repo_root/partition_graph" --graph "$graph_path" "$@"
