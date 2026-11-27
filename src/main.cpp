#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace pagelab {

struct TraceRecord {
    char op;
    uint64_t address;
    uint32_t size;
};

struct SimResult {
    std::string policy_name;
    uint32_t num_frames;
    uint32_t page_size_bytes;
    uint32_t tlb_entries;
    uint64_t total_references;
    uint64_t tlb_hits;
    uint64_t tlb_misses;
    uint64_t page_hits;
    uint64_t page_faults;
    double tlb_hit_ratio;
    double page_fault_rate;
    double eat_ns;
    double avg_working_set_size;
    uint64_t max_working_set_size;
};

std::vector<TraceRecord> load_trace_file(const std::string& filepath, uint64_t max_entries, uint32_t sample_rate);
std::vector<TraceRecord> generate_synthetic_trace(const std::string& pattern, uint64_t num_references, uint32_t working_pages, uint32_t page_size_bytes, uint32_t seed);
SimResult run_simulation(const std::vector<TraceRecord>& trace, uint32_t page_size_bytes, uint32_t num_frames, uint32_t tlb_entries, const std::string& policy_name);
SimResult run_simulation_advanced(const std::vector<TraceRecord>& trace, uint32_t page_size_bytes, uint32_t num_frames, uint32_t tlb_entries, const std::string& policy_name, bool enable_prefetch, uint32_t zram_capacity, const std::string& json_out_path);
void print_sim_report(const SimResult& s);
void export_sim_csv(const std::string& filepath, const std::vector<SimResult>& rows);

} // namespace pagelab

using namespace pagelab;

static void print_usage(const char* prog) {
    std::cout << "Usage: " << prog << " [options]\n"
              << "  --trace <file>          Path to Valgrind lackey or hex trace file\n"
              << "  --synthetic <pattern>   belady | sequential | loop | random | locality\n"
              << "  --refs <N>              Number of synthetic references (default: 50000)\n"
              << "  --working-pages <W>     Unique pages for synthetic workload (default: 64)\n"
              << "  --max-entries <N>       Cap trace entries read from file (0 = unlimited)\n"
              << "  --sample <N>            Read every N-th trace line (default: 1)\n"
              << "  --page-size <bytes>     Page size in bytes, power of 2 (default: 4096)\n"
              << "  --frames <F>            Number of physical frames (default: 16)\n"
              << "  --tlb <T>               Number of TLB entries (default: 16)\n"
              << "  --zram <Z>              Compressed zram pool capacity in pages (default: 0)\n"
              << "  --prefetch              Enable hardware stride prefetcher\n"
              << "  --policy <P>            FIFO | LRU | CLOCK | LFU | OPTIMAL | ALL (default: LRU)\n"
              << "  --sweep <min:max:step>  Sweep frame counts (e.g., 4:64:4)\n"
              << "  --csv <file>            Export simulation metrics to CSV\n"
              << "  --visual-json <file>    Export step-by-step animation JSON for dashboard\n";
}

int main(int argc, char* argv[]) {
    std::string trace_file;
    std::string synth_pattern;
    uint64_t num_refs      = 50000;
    uint32_t working_pages = 64;
    uint64_t max_entries   = 0;
    uint32_t sample_rate   = 1;
    uint32_t page_size     = 4096;
    uint32_t num_frames    = 16;
    uint32_t tlb_entries   = 16;
    uint32_t zram_capacity = 0;
    bool enable_prefetch   = false;
    std::string policy_arg = "LRU";
    std::string sweep_arg;
    std::string csv_file;
    std::string visual_json;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--trace" && i + 1 < argc) {
            trace_file = argv[++i];
        } else if (arg == "--synthetic" && i + 1 < argc) {
            synth_pattern = argv[++i];
        } else if (arg == "--refs" && i + 1 < argc) {
            num_refs = std::stoull(argv[++i]);
        } else if (arg == "--working-pages" && i + 1 < argc) {
            working_pages = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--max-entries" && i + 1 < argc) {
            max_entries = std::stoull(argv[++i]);
        } else if (arg == "--sample" && i + 1 < argc) {
            sample_rate = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--page-size" && i + 1 < argc) {
            page_size = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--frames" && i + 1 < argc) {
            num_frames = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--tlb" && i + 1 < argc) {
            tlb_entries = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--zram" && i + 1 < argc) {
            zram_capacity = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--prefetch") {
            enable_prefetch = true;
        } else if (arg == "--policy" && i + 1 < argc) {
            policy_arg = argv[++i];
        } else if (arg == "--sweep" && i + 1 < argc) {
            sweep_arg = argv[++i];
        } else if (arg == "--csv" && i + 1 < argc) {
            csv_file = argv[++i];
        } else if (arg == "--visual-json" && i + 1 < argc) {
            visual_json = argv[++i];
        } else {
            std::cerr << "Unknown or incomplete option: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    try {
        std::vector<TraceRecord> trace;
        if (!trace_file.empty()) {
            trace = load_trace_file(trace_file, max_entries, sample_rate);
        } else if (!synth_pattern.empty()) {
            trace = generate_synthetic_trace(synth_pattern, num_refs, working_pages, page_size, 42);
        } else {
            trace = generate_synthetic_trace("belady", 0, 0, page_size, 42);
        }

        if (trace.empty()) {
            std::cerr << "Error: Loaded trace contains 0 memory references.\n";
            return 1;
        }

        if (!visual_json.empty()) {
            SimResult stats = run_simulation_advanced(
                trace, page_size, num_frames, tlb_entries, policy_arg,
                enable_prefetch, zram_capacity, visual_json);
            print_sim_report(stats);
            return 0;
        }

        std::vector<std::string> policies;
        if (policy_arg == "ALL" || policy_arg == "all") {
            policies = {"FIFO", "LRU", "CLOCK", "LFU", "OPTIMAL"};
        } else {
            policies = {policy_arg};
        }

        std::vector<uint32_t> frame_counts;
        if (!sweep_arg.empty()) {
            size_t c1 = sweep_arg.find(':');
            size_t c2 = sweep_arg.find(':', c1 + 1);
            uint32_t f_min  = static_cast<uint32_t>(std::stoul(sweep_arg.substr(0, c1)));
            uint32_t f_max  = static_cast<uint32_t>(std::stoul(sweep_arg.substr(c1 + 1, c2 - c1 - 1)));
            uint32_t f_step = static_cast<uint32_t>(std::stoul(sweep_arg.substr(c2 + 1)));
            for (uint32_t f = f_min; f <= f_max; f += f_step) {
                frame_counts.push_back(f);
            }
        } else {
            frame_counts.push_back(num_frames);
        }

        std::vector<SimResult> all_results;
        for (uint32_t f : frame_counts) {
            for (const auto& pol : policies) {
                SimResult stats = run_simulation(trace, page_size, f, tlb_entries, pol);
                all_results.push_back(stats);
                if (sweep_arg.empty()) {
                    print_sim_report(stats);
                }
            }
        }

        if (!sweep_arg.empty()) {
            std::cout << "Completed sweep across " << frame_counts.size()
                      << " frame configurations x " << policies.size() << " policies.\n";
        }

        if (!csv_file.empty()) {
            export_sim_csv(csv_file, all_results);
            std::cout << "Exported results to " << csv_file << "\n";
        }
    } catch (const std::exception& ex) {
        std::cerr << "Fatal error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
