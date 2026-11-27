#include <algorithm>
#include <cstdint>
#include <deque>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pagelab {

struct PageTable;
struct TLB;
struct ReplacementPolicy;
struct StatsCollector;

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

PageTable* pt_create();
void pt_destroy(PageTable* pt);
bool pt_lookup(PageTable* pt, uint64_t vpn, uint32_t& out_frame, bool& out_dirty);
void pt_mark_access(PageTable* pt, uint64_t vpn, bool is_write);
void pt_map(PageTable* pt, uint64_t vpn, uint32_t frame, bool is_write);
void pt_invalidate(PageTable* pt, uint64_t vpn);

TLB* tlb_create(uint32_t capacity);
void tlb_destroy(TLB* tlb);
bool tlb_lookup(TLB* tlb, uint64_t vpn, uint32_t& out_frame);
void tlb_insert(TLB* tlb, uint64_t vpn, uint32_t frame);
void tlb_invalidate(TLB* tlb, uint64_t vpn);

ReplacementPolicy* policy_create(const std::string& name, uint32_t frames, const std::vector<uint64_t>& vpn_trace);
void policy_destroy(ReplacementPolicy* pol);
void policy_advance_time(ReplacementPolicy* pol, uint64_t idx);
void policy_on_access(ReplacementPolicy* pol, uint32_t frame);
uint32_t policy_choose_victim(ReplacementPolicy* pol);
void policy_on_load(ReplacementPolicy* pol, uint32_t frame, uint64_t vpn);
std::string policy_get_name(ReplacementPolicy* pol);

StatsCollector* stats_create(uint32_t frames, uint32_t page_sz, uint32_t tlb_sz);
void stats_destroy(StatsCollector* sc);
void stats_record(StatsCollector* sc, uint64_t vpn, bool tlb_hit, bool page_fault);
SimResult stats_finalize(StatsCollector* sc, const std::string& policy_name);

uint32_t compute_offset_bits(uint32_t page_size_bytes) {
    if (page_size_bytes == 0 || (page_size_bytes & (page_size_bytes - 1)) != 0) {
        throw std::invalid_argument("Page size must be a non-zero power of two");
    }
    uint32_t bits = 0;
    while ((1u << bits) < page_size_bytes) {
        ++bits;
    }
    return bits;
}

SimResult run_simulation_advanced(
    const std::vector<TraceRecord>& trace,
    uint32_t page_size_bytes,
    uint32_t num_frames,
    uint32_t tlb_entries,
    const std::string& policy_name,
    bool enable_prefetch,
    uint32_t zram_capacity,
    const std::string& json_out_path) {
    if (num_frames == 0) {
        throw std::invalid_argument("Number of physical frames must be > 0");
    }

    uint32_t offset_bits = compute_offset_bits(page_size_bytes);
    uint64_t offset_mask = (1ULL << offset_bits) - 1;

    std::vector<uint64_t> vpn_trace;
    vpn_trace.reserve(trace.size());
    for (const auto& rec : trace) {
        vpn_trace.push_back(rec.address >> offset_bits);
    }

    PageTable* pt          = pt_create();
    TLB* tlb               = tlb_create(tlb_entries);
    ReplacementPolicy* pol = policy_create(policy_name, num_frames, vpn_trace);
    StatsCollector* stats  = stats_create(num_frames, page_size_bytes, tlb_entries);

    uint32_t next_free_frame = 0;
    std::vector<int64_t> frame_to_vpn(num_frames, -1);
    std::vector<bool> frame_prefetched(num_frames, false);

    std::deque<uint64_t> zram_pool;
    uint64_t zram_hits = 0;
    uint64_t prefetch_hits = 0;

    int64_t last_vpn = -1;
    int64_t last_stride = 0;

    auto load_page_into_ram = [&](uint64_t target_vpn, bool is_write, bool is_prefetch, int64_t& evicted_out) -> uint32_t {
        uint32_t frame = 0;
        evicted_out = -1;
        if (next_free_frame < num_frames) {
            frame = next_free_frame++;
        } else {
            frame = policy_choose_victim(pol);
            evicted_out = frame_to_vpn[frame];
            pt_invalidate(pt, static_cast<uint64_t>(evicted_out));
            tlb_invalidate(tlb, static_cast<uint64_t>(evicted_out));

            if (zram_capacity > 0) {
                auto zit = std::find(zram_pool.begin(), zram_pool.end(), static_cast<uint64_t>(evicted_out));
                if (zit == zram_pool.end()) {
                    if (zram_pool.size() >= zram_capacity) {
                        zram_pool.pop_front();
                    }
                    zram_pool.push_back(static_cast<uint64_t>(evicted_out));
                }
            }
        }
        pt_map(pt, target_vpn, frame, is_write);
        frame_to_vpn[frame] = static_cast<int64_t>(target_vpn);
        frame_prefetched[frame] = is_prefetch;
        policy_on_load(pol, frame, target_vpn);
        if (!is_prefetch) {
            tlb_insert(tlb, target_vpn, frame);
        }
        return frame;
    };

    std::ofstream jout;
    bool log_json = !json_out_path.empty();
    if (log_json) {
        jout.open(json_out_path, std::ios::trunc);
        jout << "{\n  \"policy\": \"" << policy_get_name(pol) << "\",\n"
             << "  \"num_frames\": " << num_frames << ",\n"
             << "  \"prefetch\": " << (enable_prefetch ? "true" : "false") << ",\n"
             << "  \"zram_capacity\": " << zram_capacity << ",\n"
             << "  \"steps\": [\n";
    }

    size_t max_visual_steps = std::min<size_t>(trace.size(), 250);

    for (uint64_t i = 0; i < trace.size(); ++i) {
        policy_advance_time(pol, i);

        uint64_t vpn    = vpn_trace[i];
        uint64_t offset = trace[i].address & offset_mask;
        bool is_write   = (trace[i].op == 'S' || trace[i].op == 'M');

        std::string event_type = "DISK_FAULT";
        uint32_t target_frame  = 0;
        int64_t evicted_vpn    = -1;
        int64_t prefetched_vpn = -1;

        uint32_t hit_frame = 0;
        bool dummy_dirty   = false;

        if (tlb_lookup(tlb, vpn, hit_frame)) {
            policy_on_access(pol, hit_frame);
            stats_record(stats, vpn, true, false);
            event_type   = "TLB_HIT";
            target_frame = hit_frame;
        } else if (pt_lookup(pt, vpn, hit_frame, dummy_dirty)) {
            pt_mark_access(pt, vpn, is_write);
            tlb_insert(tlb, vpn, hit_frame);
            policy_on_access(pol, hit_frame);
            stats_record(stats, vpn, false, false);
            if (frame_prefetched[hit_frame]) {
                event_type = "PREFETCH_HIT";
                frame_prefetched[hit_frame] = false;
                ++prefetch_hits;
            } else {
                event_type = "PT_HIT";
            }
            target_frame = hit_frame;
        } else {
            auto zit = std::find(zram_pool.begin(), zram_pool.end(), vpn);
            if (zram_capacity > 0 && zit != zram_pool.end()) {
                zram_pool.erase(zit);
                target_frame = load_page_into_ram(vpn, is_write, false, evicted_vpn);
                stats_record(stats, vpn, false, true);
                event_type = "ZRAM_HIT";
                ++zram_hits;
            } else {
                target_frame = load_page_into_ram(vpn, is_write, false, evicted_vpn);
                stats_record(stats, vpn, false, true);
                event_type = "DISK_FAULT";
            }
        }

        if (enable_prefetch && last_vpn >= 0) {
            int64_t stride = static_cast<int64_t>(vpn) - last_vpn;
            if (stride != 0 && stride == last_stride) {
                int64_t pred = static_cast<int64_t>(vpn) + stride;
                if (pred >= 0) {
                    uint64_t pred_vpn = static_cast<uint64_t>(pred);
                    uint32_t tmp_f = 0;
                    bool tmp_d = false;
                    if (!pt_lookup(pt, pred_vpn, tmp_f, tmp_d)) {
                        int64_t pf_evict = -1;
                        load_page_into_ram(pred_vpn, false, true, pf_evict);
                        prefetched_vpn = static_cast<int64_t>(pred_vpn);
                    }
                }
            }
            last_stride = stride;
        }
        last_vpn = static_cast<int64_t>(vpn);

        if (log_json && i < max_visual_steps) {
            if (i > 0) jout << ",\n";
            jout << "    {\"step\": " << (i + 1)
                 << ", \"op\": \"" << trace[i].op << "\""
                 << ", \"vpn\": " << vpn
                 << ", \"offset\": " << offset
                 << ", \"event\": \"" << event_type << "\""
                 << ", \"frame\": " << target_frame
                 << ", \"evicted_vpn\": " << evicted_vpn
                 << ", \"prefetched_vpn\": " << prefetched_vpn
                 << ", \"frames\": [";
            for (uint32_t f = 0; f < num_frames; ++f) {
                if (f > 0) jout << ",";
                jout << frame_to_vpn[f];
            }
            jout << "], \"zram\": [";
            for (size_t z = 0; z < zram_pool.size(); ++z) {
                if (z > 0) jout << ",";
                jout << zram_pool[z];
            }
            jout << "]}";
        }
    }

    SimResult result = stats_finalize(stats, policy_get_name(pol));

    if (result.total_references > 0 && zram_hits > 0) {
        double saved_ns = static_cast<double>(zram_hits) * (8000000.0 - 2000.0);
        result.eat_ns -= (saved_ns / static_cast<double>(result.total_references));
    }

    if (log_json) {
        jout << "\n  ],\n"
             << "  \"summary\": {\n"
             << "    \"total_references\": " << result.total_references << ",\n"
             << "    \"tlb_hits\": " << result.tlb_hits << ",\n"
             << "    \"tlb_hit_ratio\": " << result.tlb_hit_ratio << ",\n"
             << "    \"page_faults\": " << result.page_faults << ",\n"
             << "    \"zram_hits\": " << zram_hits << ",\n"
             << "    \"prefetch_hits\": " << prefetch_hits << ",\n"
             << "    \"page_fault_rate\": " << result.page_fault_rate << ",\n"
             << "    \"eat_ns\": " << result.eat_ns << "\n"
             << "  }\n}\n";
        jout.close();
    }

    stats_destroy(stats);
    policy_destroy(pol);
    tlb_destroy(tlb);
    pt_destroy(pt);

    return result;
}

SimResult run_simulation_visual(
    const std::vector<TraceRecord>& trace,
    uint32_t page_size_bytes,
    uint32_t num_frames,
    uint32_t tlb_entries,
    const std::string& policy_name,
    const std::string& json_out_path) {
    return run_simulation_advanced(trace, page_size_bytes, num_frames, tlb_entries, policy_name, false, 0, json_out_path);
}

SimResult run_simulation(
    const std::vector<TraceRecord>& trace,
    uint32_t page_size_bytes,
    uint32_t num_frames,
    uint32_t tlb_entries,
    const std::string& policy_name) {
    return run_simulation_advanced(trace, page_size_bytes, num_frames, tlb_entries, policy_name, false, 0, "");
}

} // namespace pagelab
