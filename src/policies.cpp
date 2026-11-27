#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <list>
#include <memory>
#include <queue>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace pagelab {

class ReplacementPolicy {
public:
    virtual ~ReplacementPolicy() = default;
    virtual void on_access(uint32_t frame) = 0;
    virtual uint32_t choose_victim() = 0;
    virtual void on_load(uint32_t frame, uint64_t vpn) = 0;
    virtual void advance_time(uint64_t /*trace_index*/) {}
    virtual std::string name() const = 0;
};

class FIFOPolicy : public ReplacementPolicy {
public:
    explicit FIFOPolicy(uint32_t num_frames) : in_queue_(num_frames, false) {}
    void on_access(uint32_t) override {}
    uint32_t choose_victim() override {
        if (fifo_queue_.empty()) {
            throw std::runtime_error("FIFOPolicy: empty queue");
        }
        uint32_t victim = fifo_queue_.front();
        fifo_queue_.pop();
        in_queue_[victim] = false;
        return victim;
    }
    void on_load(uint32_t frame, uint64_t) override {
        if (!in_queue_[frame]) {
            fifo_queue_.push(frame);
            in_queue_[frame] = true;
        }
    }
    std::string name() const override { return "FIFO"; }

private:
    std::queue<uint32_t> fifo_queue_;
    std::vector<bool> in_queue_;
};

class LRUPolicy : public ReplacementPolicy {
public:
    explicit LRUPolicy(uint32_t num_frames)
        : pos_(num_frames), present_(num_frames, false) {}
    void on_access(uint32_t frame) override {
        if (present_[frame]) {
            lru_list_.splice(lru_list_.begin(), lru_list_, pos_[frame]);
        }
    }
    uint32_t choose_victim() override {
        if (lru_list_.empty()) {
            throw std::runtime_error("LRUPolicy: empty list");
        }
        uint32_t victim = lru_list_.back();
        lru_list_.pop_back();
        present_[victim] = false;
        return victim;
    }
    void on_load(uint32_t frame, uint64_t) override {
        if (present_[frame]) {
            lru_list_.erase(pos_[frame]);
        }
        lru_list_.push_front(frame);
        pos_[frame] = lru_list_.begin();
        present_[frame] = true;
    }
    std::string name() const override { return "LRU"; }

private:
    std::list<uint32_t> lru_list_;
    std::vector<std::list<uint32_t>::iterator> pos_;
    std::vector<bool> present_;
};

class ClockPolicy : public ReplacementPolicy {
public:
    explicit ClockPolicy(uint32_t num_frames)
        : num_frames_(num_frames), hand_(0), ref_bit_(num_frames, false) {}
    void on_access(uint32_t frame) override {
        ref_bit_[frame] = true;
    }
    uint32_t choose_victim() override {
        while (true) {
            if (!ref_bit_[hand_]) {
                uint32_t victim = hand_;
                hand_ = (hand_ + 1) % num_frames_;
                return victim;
            }
            ref_bit_[hand_] = false;
            hand_ = (hand_ + 1) % num_frames_;
        }
    }
    void on_load(uint32_t frame, uint64_t) override {
        ref_bit_[frame] = true;
    }
    std::string name() const override { return "CLOCK"; }

private:
    uint32_t num_frames_;
    uint32_t hand_ = 0;
    std::vector<bool> ref_bit_;
};

class LFUPolicy : public ReplacementPolicy {
public:
    explicit LFUPolicy(uint32_t num_frames)
        : num_frames_(num_frames), freq_(num_frames, 0), last_used_(num_frames, 0) {}
    void on_access(uint32_t frame) override {
        ++timer_;
        ++freq_[frame];
        last_used_[frame] = timer_;
    }
    uint32_t choose_victim() override {
        uint32_t victim = 0;
        uint64_t min_freq = std::numeric_limits<uint64_t>::max();
        uint64_t oldest_time = std::numeric_limits<uint64_t>::max();
        for (uint32_t f = 0; f < num_frames_; ++f) {
            if (freq_[f] < min_freq || (freq_[f] == min_freq && last_used_[f] < oldest_time)) {
                min_freq = freq_[f];
                oldest_time = last_used_[f];
                victim = f;
            }
        }
        return victim;
    }
    void on_load(uint32_t frame, uint64_t) override {
        ++timer_;
        freq_[frame] = 1;
        last_used_[frame] = timer_;
    }
    std::string name() const override { return "LFU"; }

private:
    uint32_t num_frames_;
    uint64_t timer_ = 0;
    std::vector<uint64_t> freq_;
    std::vector<uint64_t> last_used_;
};

class OptimalPolicy : public ReplacementPolicy {
public:
    OptimalPolicy(uint32_t num_frames, const std::vector<uint64_t>& vpn_trace)
        : num_frames_(num_frames),
          frame_next_use_(num_frames, std::numeric_limits<uint64_t>::max()),
          next_use_(vpn_trace.size(), std::numeric_limits<uint64_t>::max()) {
        std::unordered_map<uint64_t, uint64_t> last_seen;
        for (size_t i = vpn_trace.size(); i > 0; --i) {
            size_t idx = i - 1;
            uint64_t vpn = vpn_trace[idx];
            auto it = last_seen.find(vpn);
            if (it != last_seen.end()) {
                next_use_[idx] = it->second;
            }
            last_seen[vpn] = static_cast<uint64_t>(idx);
        }
    }

    void advance_time(uint64_t trace_index) override {
        current_index_ = trace_index;
    }

    void on_access(uint32_t frame) override {
        frame_next_use_[frame] = (current_index_ < next_use_.size())
                                     ? next_use_[current_index_]
                                     : std::numeric_limits<uint64_t>::max();
    }

    uint32_t choose_victim() override {
        uint32_t victim = 0;
        uint64_t farthest_use = 0;
        for (uint32_t f = 0; f < num_frames_; ++f) {
            if (frame_next_use_[f] > farthest_use) {
                farthest_use = frame_next_use_[f];
                victim = f;
            }
        }
        return victim;
    }

    void on_load(uint32_t frame, uint64_t) override {
        frame_next_use_[frame] = (current_index_ < next_use_.size())
                                     ? next_use_[current_index_]
                                     : std::numeric_limits<uint64_t>::max();
    }

    std::string name() const override { return "OPTIMAL"; }

private:
    uint32_t num_frames_;
    uint64_t current_index_ = 0;
    std::vector<uint64_t> frame_next_use_;
    std::vector<uint64_t> next_use_;
};

ReplacementPolicy* policy_create(
    const std::string& policy_name,
    uint32_t num_frames,
    const std::vector<uint64_t>& vpn_trace) {
    std::string upper = policy_name;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    if (upper == "FIFO")    return new FIFOPolicy(num_frames);
    if (upper == "LRU")     return new LRUPolicy(num_frames);
    if (upper == "CLOCK")   return new ClockPolicy(num_frames);
    if (upper == "LFU")     return new LFUPolicy(num_frames);
    if (upper == "OPTIMAL" || upper == "OPT") return new OptimalPolicy(num_frames, vpn_trace);

    throw std::invalid_argument("Unknown replacement policy: " + policy_name);
}

void policy_destroy(ReplacementPolicy* pol) { delete pol; }
void policy_advance_time(ReplacementPolicy* pol, uint64_t idx) { pol->advance_time(idx); }
void policy_on_access(ReplacementPolicy* pol, uint32_t frame) { pol->on_access(frame); }
uint32_t policy_choose_victim(ReplacementPolicy* pol) { return pol->choose_victim(); }
void policy_on_load(ReplacementPolicy* pol, uint32_t frame, uint64_t vpn) { pol->on_load(frame, vpn); }
std::string policy_get_name(ReplacementPolicy* pol) { return pol->name(); }

}