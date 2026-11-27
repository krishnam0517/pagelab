#include <algorithm>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace pagelab {

struct SimResult {
    std::string policy_name;
    uint32_t num_frames         = 0;
    uint32_t page_size_bytes    = 0;
    uint32_t tlb_entries        = 0;

    uint64_t total_references   = 0;
    uint64_t tlb_hits           = 0;
    uint64_t tlb_misses         = 0;
    uint64_t page_hits          = 0;
    uint64_t page_faults        = 0;

    double tlb_hit_ratio        = 0.0;
    double page_fault_rate      = 0.0;
    double eat_ns               = 0.0;
    double avg_working_set_size = 0.0;
    uint64_t max_working_set_size = 0;
};

class StatsCollector {
public:
    StatsCollector(uint32_t frames, uint32_t page_sz, uint32_t tlb_sz,
                   double tlb_ns, double mem_ns, double fault_ns, uint32_t ws_win)
        : num_frames_(frames), page_size_(page_sz), tlb_entries_(tlb_sz),
          tlb_ns_(tlb_ns), mem_ns_(mem_ns), fault_ns_(fault_ns), ws_win_(ws_win) {}

    void record(uint64_t vpn, bool tlb_hit, bool page_fault) {
        ++total_refs_;
        if (tlb_hit) ++tlb_hits_;
        else ++tlb_misses_;

        if (page_fault) ++page_faults_;
        else ++page_hits_;

        if (ws_win_ > 0) {
            ws_window_.push_back(vpn);
            ws_counts_[vpn]++;
            if (ws_window_.size() > ws_win_) {
                uint64_t oldest = ws_window_.front();
                ws_window_.pop_front();
                auto it = ws_counts_.find(oldest);
                if (it != ws_counts_.end() && --(it->second) == 0) {
                    ws_counts_.erase(it);
                }
            }
            uint64_t cur = static_cast<uint64_t>(ws_counts_.size());
            ws_sum_ += cur;
            ws_max_ = std::max(ws_max_, cur);
        }
    }

    SimResult build(const std::string& policy_name) const {
        SimResult s;
        s.policy_name      = policy_name;
        s.num_frames       = num_frames_;
        s.page_size_bytes  = page_size_;
        s.tlb_entries      = tlb_entries_;
        s.total_references = total_refs_;
        s.tlb_hits         = tlb_hits_;
        s.tlb_misses       = tlb_misses_;
        s.page_hits        = page_hits_;
        s.page_faults      = page_faults_;

        if (total_refs_ > 0) {
            double n = static_cast<double>(total_refs_);
            s.tlb_hit_ratio   = static_cast<double>(tlb_hits_) / n;
            s.page_fault_rate = static_cast<double>(page_faults_) / n;
            double tlb_miss_rate = 1.0 - s.tlb_hit_ratio;
            s.eat_ns = tlb_ns_ + (tlb_miss_rate * mem_ns_) + (s.page_fault_rate * fault_ns_);
            s.avg_working_set_size = static_cast<double>(ws_sum_) / n;
            s.max_working_set_size = ws_max_;
        }
        return s;
    }

private:
    uint32_t num_frames_, page_size_, tlb_entries_;
    double tlb_ns_, mem_ns_, fault_ns_;
    uint32_t ws_win_;

    uint64_t total_refs_ = 0, tlb_hits_ = 0, tlb_misses_ = 0;
    uint64_t page_hits_ = 0, page_faults_ = 0;
    std::deque<uint64_t> ws_window_;
    std::unordered_map<uint64_t, uint32_t> ws_counts_;
    uint64_t ws_sum_ = 0, ws_max_ = 0;
};

StatsCollector* stats_create(uint32_t frames, uint32_t page_sz, uint32_t tlb_sz) {
    return new StatsCollector(frames, page_sz, tlb_sz, 1.0, 100.0, 8000000.0, 1000);
}

void stats_destroy(StatsCollector* sc) { delete sc; }
void stats_record(StatsCollector* sc, uint64_t vpn, bool tlb_hit, bool page_fault) {
    sc->record(vpn, tlb_hit, page_fault);
}
SimResult stats_finalize(StatsCollector* sc, const std::string& policy_name) {
    return sc->build(policy_name);
}

void print_sim_report(const SimResult& s) {
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "====================================================\n"
              << " Policy            : " << s.policy_name << "\n"
              << " Frames / PageSize : " << s.num_frames << " frames (" << s.page_size_bytes << " B)\n"
              << " TLB Entries       : " << s.tlb_entries << "\n"
              << " Total References  : " << s.total_references << "\n"
              << " TLB Hits / Misses : " << s.tlb_hits << " / " << s.tlb_misses
              << " (Hit Ratio: " << (s.tlb_hit_ratio * 100.0) << "%)\n"
              << " Page Faults       : " << s.page_faults
              << " (Fault Rate: " << (s.page_fault_rate * 100.0) << "%)\n"
              << " Effective Access  : " << s.eat_ns << " ns\n"
              << " Working Set (Avg) : " << s.avg_working_set_size
              << " pages (Max: " << s.max_working_set_size << ")\n"
              << "====================================================\n";
}

void export_sim_csv(const std::string& filepath, const std::vector<SimResult>& rows) {
    std::ofstream out(filepath, std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("Failed to open CSV output file: " + filepath);
    }

    out << "policy,frames,page_size,tlb_entries,references,tlb_hits,tlb_misses,"
        << "tlb_hit_ratio,page_faults,page_fault_rate,eat_ns,avg_ws,max_ws\n";

    out << std::fixed << std::setprecision(6);
    for (const auto& s : rows) {
        out << s.policy_name << ","
            << s.num_frames << ","
            << s.page_size_bytes << ","
            << s.tlb_entries << ","
            << s.total_references << ","
            << s.tlb_hits << ","
            << s.tlb_misses << ","
            << s.tlb_hit_ratio << ","
            << s.page_faults << ","
            << s.page_fault_rate << ","
            << s.eat_ns << ","
            << s.avg_working_set_size << ","
            << s.max_working_set_size << "\n";
    }
}

}