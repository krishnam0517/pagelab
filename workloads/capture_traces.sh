set -euo pipefail

mkdir -p traces
make workloads

if ! command -v valgrind &> /dev/null; then
    echo "Valgrind not found. Generating synthetic fallback traces instead..."
    ./bin/pagelab --synthetic locality --refs 100000 --working-pages 64 --policy ALL --sweep 4:64:4 --csv results/sweep_fallback.csv
    exit 0
fi

echo "Capturing Valgrind lackey trace for quicksort..."
valgrind --tool=lackey --trace-mem=yes ./bin/quicksort 2> traces/quicksort.trace

echo "Capturing Valgrind lackey trace for matmul..."
valgrind --tool=lackey --trace-mem=yes ./bin/matmul 2> traces/matmul.trace

echo "Traces saved in traces/"