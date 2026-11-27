#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>

namespace pagelab {

struct PageTableEntry {
    bool valid      = false;
    bool referenced = false;
    bool dirty      = false;
    uint32_t frame  = 0;
};

class PageTable {
public:
    static constexpr uint32_t LEVELS     = 4;
    static constexpr uint32_t LEVEL_BITS = 9;
    static constexpr uint32_t TABLE_SIZE = 1u << LEVEL_BITS;
    static constexpr uint64_t LEVEL_MASK = TABLE_SIZE - 1;

    PageTable() : root_(std::make_unique<Node>()), node_count_(1) {}

    static uint32_t get_level_index(uint64_t vpn, uint32_t level) {
        if (level >= LEVELS) {
            throw std::out_of_range("PageTable level out of range");
        }
        uint32_t shift = (LEVELS - 1 - level) * LEVEL_BITS;
        return static_cast<uint32_t>((vpn >> shift) & LEVEL_MASK);
    }

    PageTableEntry* lookup(uint64_t vpn) {
        Node* curr = root_.get();
        for (uint32_t lvl = 0; lvl < LEVELS - 1; ++lvl) {
            uint32_t idx = get_level_index(vpn, lvl);
            if (!curr->children[idx]) {
                return nullptr;
            }
            curr = curr->children[idx].get();
        }
        uint32_t leaf_idx = get_level_index(vpn, LEVELS - 1);
        PageTableEntry& pte = curr->entries[leaf_idx];
        return pte.valid ? &pte : nullptr;
    }

    void map(uint64_t vpn, uint32_t frame, bool is_write) {
        Node* curr = root_.get();
        for (uint32_t lvl = 0; lvl < LEVELS - 1; ++lvl) {
            uint32_t idx = get_level_index(vpn, lvl);
            if (!curr->children[idx]) {
                curr->children[idx] = std::make_unique<Node>();
                ++node_count_;
            }
            curr = curr->children[idx].get();
        }
        uint32_t leaf_idx = get_level_index(vpn, LEVELS - 1);
        PageTableEntry& pte = curr->entries[leaf_idx];
        pte.valid = true;
        pte.referenced = true;
        if (is_write) {
            pte.dirty = true;
        }
        pte.frame = frame;
    }

    void invalidate(uint64_t vpn) {
        Node* curr = root_.get();
        for (uint32_t lvl = 0; lvl < LEVELS - 1; ++lvl) {
            uint32_t idx = get_level_index(vpn, lvl);
            if (!curr->children[idx]) {
                return;
            }
            curr = curr->children[idx].get();
        }
        uint32_t leaf_idx = get_level_index(vpn, LEVELS - 1);
        curr->entries[leaf_idx].valid = false;
        curr->entries[leaf_idx].referenced = false;
        curr->entries[leaf_idx].dirty = false;
    }

    uint64_t allocated_nodes() const { return node_count_; }

private:
    struct Node {
        std::array<std::unique_ptr<Node>, TABLE_SIZE> children;
        std::array<PageTableEntry, TABLE_SIZE> entries;
    };

    std::unique_ptr<Node> root_;
    uint64_t node_count_ = 1;
};

PageTable* pt_create() {
    return new PageTable();
}

void pt_destroy(PageTable* pt) {
    delete pt;
}

uint32_t pt_level_index(uint64_t vpn, uint32_t level) {
    return PageTable::get_level_index(vpn, level);
}

bool pt_lookup(PageTable* pt, uint64_t vpn, uint32_t& out_frame, bool& out_dirty) {
    PageTableEntry* pte = pt->lookup(vpn);
    if (!pte) return false;
    out_frame = pte->frame;
    out_dirty = pte->dirty;
    return true;
}

void pt_mark_access(PageTable* pt, uint64_t vpn, bool is_write) {
    PageTableEntry* pte = pt->lookup(vpn);
    if (pte) {
        pte->referenced = true;
        if (is_write) pte->dirty = true;
    }
}

void pt_map(PageTable* pt, uint64_t vpn, uint32_t frame, bool is_write) {
    pt->map(vpn, frame, is_write);
}

void pt_invalidate(PageTable* pt, uint64_t vpn) {
    pt->invalidate(vpn);
}

}