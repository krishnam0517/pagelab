# PageLab — Trace-Driven Virtual Memory Simulator & Web Studio

**PageLab** is a demand-paged virtual memory simulator written in C++17 with an interactive web-based visual workbench (`PageLab Studio`). It models a 4-level sparse page table, an LRU Translation Lookaside Buffer (TLB), five page replacement policies, a hardware stride prefetcher, and a compressed `zram` tiered swap pool—tested against both classic anomaly sequences and real memory traces captured via Valgrind `lackey`.

---

## Key Features

- **4-Level Sparse Page Table:** Allocates intermediate directory nodes on demand (`9 bits` per level across a 36-bit VPN space) to handle 64-bit Valgrind memory addresses without massive memory overhead.
- **Configurable LRU TLB:** Simulates hardware translation caching with configurable entry capacity and automatic invalidation upon page eviction.
- **5 Page Replacement Algorithms:**
  - **FIFO** (First-In, First-Out — demonstrates Belady's Anomaly)
  - **LRU** (Least Recently Used)
  - **Clock** (Second-Chance circular hand algorithm)
  - **LFU** (Least Frequently Used with LRU tie-breaking)
  - **Optimal** (Belady's offline look-ahead baseline in $O(N)$ precomputation)
- **Modern OS Extensions:**
  - **Hardware Stride Prefetcher (`--prefetch`):** Detects sequential/stride VPN deltas and pre-loads predicted pages prior to faulting.
  - **Compressed `zram` Tiered Memory (`--zram`):** Captures evicted pages in an in-memory compressed pool (`2,000 ns` decompression vs. `8,000,000 ns` disk fault penalty).
- **PageLab Studio (Web Workbench):** Interactive browser interface with 4 workspaces (*Live Pipeline Debugger*, *Trace File Studio*, *Frame Sweep & Thrashing Analyzer*, and *Custom Trace Sandbox*) plus one-click CSV report exports.

---

## Project Structure

pagelab/\
├── Makefile                    # Builds simulator, test suite, and C workloads\
├── README.md                   # Project documentation\
├── .vscode/                    # VS Code tasks, launch, and C++ IntelliSense configs\
├── src/\
│   ├── page_table.cpp          # Sparse 4-level on-demand page table\
│   ├── tlb.cpp                 # Configurable LRU TLB cache\
│   ├── policies.cpp            # FIFO, LRU, Clock, LFU, and Optimal policies\
│   ├── trace_reader.cpp        # Valgrind lackey parser & synthetic trace generators\
│   ├── stats_engine.cpp        # Fault rate, TLB hit ratio, EAT, working set & CSV export\
│   ├── frame_manager.cpp       # Core memory pipeline, stride prefetcher & zram engine\
│   └── main.cpp                # CLI entry point & frame-sweep runner\
├── tests/\
│   └── test_suite.cpp          # Automated verification for all 5 core test cases\
├── workloads/\
│   ├── capture_traces.sh       # Valgrind lackey trace capture script\
│   ├── quicksort.c             # Real workload 1 (10,000 integers)\
│   └── matmul.c                # Real workload 2 (100x100 matrix multiplication)\
└── scripts/\
    ├── server.py               # Zero-dependency Python HTTP backend API\
    ├── dashboard.html          # PageLab Studio interactive web interface\
    └── plot_results.py         # Matplotlib graph generator (Faults vs. Frames & EAT)\


## Prerequisites
OS: Linux or Windows Subsystem for Linux (WSL)\
Compilers & Build Tools: g++ (C++17), gcc, make\
Python: Python 3.10+ (standard library only for server.py; matplotlib and pandas optional for plot_results.py)\
Optional: valgrind (for capturing live memory traces from quicksort and matmul)

## Quick Start
# 1. Build the Simulator, Workloads & Unit Tests
cd ~/pagelab\
make clean && make all
# 2. Run the Automated Test Suite
Verify Belady's anomaly, Optimal's lower bound, sequential scans, loop thrashing, and 4-level address translation:\
./bin/test_suite
# 3. Launch PageLab Studio (Visual Web Application)
python3 scripts/server.py\
Open http://localhost:8080 in your browser to interact with the live translation pipeline, step-by-step kernel event log, frame sweeps, and trace uploader.
## CLI Usage Examples
# 1. Demonstrate Belady's Anomaly (FIFO: 9 faults at 3 frames -> 10 faults at 4 frames)
./bin/pagelab --synthetic belady --frames 3 --policy FIFO\
./bin/pagelab --synthetic belady --frames 4 --policy FIFO

# 2. Capture real Valgrind traces (or generate synthetic fallback if Valgrind is absent)
chmod +x workloads/capture_traces.sh\
./workloads/capture_traces.sh

# 3. Sweep all 5 policies across frame counts (4 to 64) and export CSV
./bin/pagelab --synthetic locality --refs 100000 --working-pages 64 --policy ALL --sweep 4:64:4 --csv results/sweep.csv

## Performance & Timing Model
Effective Access Time (**EAT**) is computed as:

$$\text{EAT} = t_{\text{TLB}} + (1 - \text{HitRatio}_{\text{TLB}}) \times t_{\text{mem}} + \text{FaultRate} \times t_{\text{fault}}$$

- **TLB Lookup ($t_{\text{TLB}}$):** `1 ns`
- **Main Memory Access ($t_{\text{mem}}$):** `100 ns`
- **Compressed `zram` Decompression:** `2,000 ns`
- **Swap Disk Page Fault ($t_{\text{fault}}$):** `8,000,000 ns` (`8 ms`)

## References
Silberschatz, Galvin, and Gagne, Operating System Concepts\
Andrew S. Tanenbaum, Modern Operating Systems\
L. A. Belady, "A Study of Replacement Algorithms for Virtual-Storage Computer", IBM Systems Journal (1966)\
Valgrind lackey Memory Tracing Documentation\
\
Save this directly to your project root in WSL and push it to GitHub with:\
git add README.md\
git commit -m "Add project README.md"\
git push
