#include <cstdint>
#include <list>
#include <unordered_map>

namespace pagelab {

class TLB {
public:
    explicit TLB(uint32_t capacity) : capacity_(capacity) {}

    bool lookup(uint64_t vpn, uint32_t& out_frame) {
        if (capacity_ == 0) return false;
        auto it = map_.find(vpn);
        if (it == map_.end()) return false;
        lru_list_.splice(lru_list_.begin(), lru_list_, it->second);
        out_frame = it->second->second;
        return true;
    }

    void insert(uint64_t vpn, uint32_t frame) {
        if (capacity_ == 0) return;
        auto it = map_.find(vpn);
        if (it != map_.end()) {
            it->second->second = frame;
            lru_list_.splice(lru_list_.begin(), lru_list_, it->second);
            return;
        }
        if (lru_list_.size() >= capacity_) {
            uint64_t victim_vpn = lru_list_.back().first;
            map_.erase(victim_vpn);
            lru_list_.pop_back();
        }
        lru_list_.emplace_front(vpn, frame);
        map_[vpn] = lru_list_.begin();
    }

    void invalidate(uint64_t vpn) {
        if (capacity_ == 0) return;
        auto it = map_.find(vpn);
        if (it != map_.end()) {
            lru_list_.erase(it->second);
            map_.erase(it);
        }
    }

    void flush() {
        lru_list_.clear();
        map_.clear();
    }

private:
    uint32_t capacity_;
    std::list<std::pair<uint64_t, uint32_t>> lru_list_;
    std::unordered_map<uint64_t, std::list<std::pair<uint64_t, uint32_t>>::iterator> map_;
};

TLB* tlb_create(uint32_t capacity) {
    return new TLB(capacity);
}

void tlb_destroy(TLB* tlb) {
    delete tlb;
}

bool tlb_lookup(TLB* tlb, uint64_t vpn, uint32_t& out_frame) {
    return tlb->lookup(vpn, out_frame);
}

void tlb_insert(TLB* tlb, uint64_t vpn, uint32_t frame) {
    tlb->insert(vpn, frame);
}

void tlb_invalidate(TLB* tlb, uint64_t vpn) {
    tlb->invalidate(vpn);
}

}