#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace pagelab {

struct PageTable;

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

std::vector<TraceRecord> generate_synthetic_trace(const std::string& pattern, uint64_t num_references, uint32_t working_pages, uint32_t page_size_bytes, uint32_t seed);
SimResult run_simulation(const std::vector<TraceRecord>& trace, uint32_t page_size_bytes, uint32_t num_frames, uint32_t tlb_entries, const std::string& policy_name);
uint32_t compute_offset_bits(uint32_t page_size_bytes);

PageTable* pt_create();
void pt_destroy(PageTable* pt);
uint32_t pt_level_index(uint64_t vpn, uint32_t level);
bool pt_lookup(PageTable* pt, uint64_t vpn, uint32_t& out_frame, bool& out_dirty);
void pt_map(PageTable* pt, uint64_t vpn, uint32_t frame, bool is_write);
void pt_invalidate(PageTable* pt, uint64_t vpn);

}

using namespace pagelab;

static void test_belady_anomaly_fifo() {
    auto trace = generate_synthetic_trace("belady", 0, 0, 4096, 42);
    SimResult s3 = run_simulation(trace, 4096, 3, 16, "FIFO");
    SimResult s4 = run_simulation(trace, 4096, 4, 16, "FIFO");

    assert(s3.page_faults == 9);
    assert(s4.page_faults == 10);
    assert(s4.page_faults > s3.page_faults);
    std::cout << "[PASS] Test 1: Belady's Anomaly on FIFO (3 frames=" << s3.page_faults
              << " faults, 4 frames=" << s4.page_faults << " faults)\n";
}

static void test_optimal_lower_bound() {
    auto trace = generate_synthetic_trace("belady", 0, 0, 4096, 42);
    SimResult s_opt = run_simulation(trace, 4096, 3, 16, "OPTIMAL");

    assert(s_opt.page_faults == 7);
    for (const auto& p : {"FIFO", "LRU", "CLOCK", "LFU"}) {
        SimResult other = run_simulation(trace, 4096, 3, 16, p);
        assert(s_opt.page_faults <= other.page_faults);
    }
    std::cout << "[PASS] Test 2: Optimal achieves 7 faults at 3 frames (strict lower bound)\n";
}

static void test_sequential_larger_than_memory() {
    auto trace = generate_synthetic_trace("sequential", 200, 50, 4096, 42);
    uint64_t f_fifo = run_simulation(trace, 4096, 10, 16, "FIFO").page_faults;
    uint64_t f_lru  = run_simulation(trace, 4096, 10, 16, "LRU").page_faults;

    assert(f_fifo == 200 && f_lru == 200);
    std::cout << "[PASS] Test 3: Sequential scan larger than memory faults on every access ("
              << f_lru << "/200)\n";
}

static void test_loop_thrashing_vs_optimal() {
    auto trace = generate_synthetic_trace("loop", 110, 11, 4096, 42);
    uint64_t f_lru = run_simulation(trace, 4096, 10, 16, "LRU").page_faults;
    uint64_t f_opt = run_simulation(trace, 4096, 10, 16, "OPTIMAL").page_faults;

    assert(f_lru == 110);
    assert(f_opt < f_lru);
    std::cout << "[PASS] Test 4: Loop slightly larger than frames (LRU faults=" << f_lru
              << ", Optimal faults=" << f_opt << ")\n";
}

static void test_address_translation() {
    uint32_t offset_bits = compute_offset_bits(4096);
    uint64_t addr = (0x12345ULL << 12) | 0xABCULL;
    uint64_t vpn = addr >> offset_bits;
    uint64_t offset = addr & ((1ULL << offset_bits) - 1);

    assert(vpn == 0x12345ULL);
    assert(offset == 0xABCULL);
    assert(pt_level_index(0x12345ULL, 3) == (0x12345ULL & 0x1FF));

    PageTable* pt = pt_create();
    pt_map(pt, 0x12345ULL, 2, true);

    uint32_t frame = 0;
    bool dirty = false;
    assert(pt_lookup(pt, 0x12345ULL, frame, dirty) && frame == 2 && dirty);

    pt_invalidate(pt, 0x12345ULL);
    assert(!pt_lookup(pt, 0x12345ULL, frame, dirty));
    pt_destroy(pt);

    std::cout << "[PASS] Test 5: Address split & 4-level sparse PageTable lookup/invalidate\n";
}

int main() {
    test_belady_anomaly_fifo();
    test_optimal_lower_bound();
    test_sequential_larger_than_memory();
    test_loop_thrashing_vs_optimal();
    test_address_translation();
    std::cout << "\nAll 5 verification tests passed successfully!\n";
    return 0;
}