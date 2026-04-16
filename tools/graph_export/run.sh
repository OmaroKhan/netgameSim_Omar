#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 2 ]]; then
  echo "Usage: $0 CONFIG OUTFILE" >&2
  exit 1
fi

config_path="$1"
out_path="$2"

if [[ ! -f "$config_path" ]]; then
  echo "graph_export run error: config file not found: $config_path" >&2
  exit 1
fi

nodes=""
extra_edges=""
max_weight=""
seed=""

while IFS='=' read -r key value; do
  [[ -z "${key}" ]] && continue
  [[ "${key}" =~ ^# ]] && continue
  case "$key" in
    nodes) nodes="$value" ;;
    extra_edges) extra_edges="$value" ;;
    max_weight) max_weight="$value" ;;
    seed) seed="$value" ;;
  esac
done < "$config_path"

if [[ -z "$nodes" || -z "$extra_edges" || -z "$max_weight" || -z "$seed" ]]; then
  echo "graph_export run error: config must define nodes, extra_edges, max_weight, and seed" >&2
  exit 1
fi

repo_root="$(cd "$(dirname "$0")/../.." && pwd)"

"$repo_root/graph_export" \
  --nodes "$nodes" \
  --extra-edges "$extra_edges" \
  --max-weight "$max_weight" \
  --seed "$seed" \
  --out "$out_path"
