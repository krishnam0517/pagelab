#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace pagelab {

struct TraceRecord {
    char op;
    uint64_t address;
    uint32_t size;
};

std::vector<TraceRecord> load_trace_file(
    const std::string& filepath,
    uint64_t max_entries,
    uint32_t sample_rate) {
    if (sample_rate == 0) sample_rate = 1;

    std::ifstream infile(filepath);
    if (!infile.is_open()) {
        throw std::runtime_error("Failed to open trace file: " + filepath);
    }

    std::vector<TraceRecord> trace;
    std::string line;
    uint64_t line_counter = 0;

    while (std::getline(infile, line)) {
        size_t pos = line.find_first_not_of(" \t\r\n");
        if (pos == std::string::npos) continue;
        line = line.substr(pos);

        if (line.rfind("==", 0) == 0 || line[0] == '#') continue;

        char op = line[0];
        if (op == 'I' || op == 'L' || op == 'S' || op == 'M') {
            size_t addr_start = line.find_first_not_of(" \t", 1);
            if (addr_start == std::string::npos) continue;

            size_t comma = line.find(',', addr_start);
            std::string addr_str = (comma != std::string::npos)
                                       ? line.substr(addr_start, comma - addr_start)
                                       : line.substr(addr_start);
            uint32_t sz = 4;
            if (comma != std::string::npos && comma + 1 < line.size()) {
                sz = static_cast<uint32_t>(std::stoul(line.substr(comma + 1)));
            }

            uint64_t addr = std::stoull(addr_str, nullptr, 16);

            ++line_counter;
            if ((line_counter - 1) % sample_rate != 0) continue;

            if (op == 'M') {
                trace.push_back({'L', addr, sz});
                if (max_entries > 0 && trace.size() >= max_entries) break;
                trace.push_back({'S', addr, sz});
            } else {
                trace.push_back({op, addr, sz});
            }
        } else if (std::isxdigit(static_cast<unsigned char>(op))) {
            ++line_counter;
            if ((line_counter - 1) % sample_rate != 0) continue;
            uint64_t addr = std::stoull(line, nullptr, 16);
            trace.push_back({'L', addr, 4});
        }

        if (max_entries > 0 && trace.size() >= max_entries) break;
    }

    return trace;
}

std::vector<TraceRecord> generate_synthetic_trace(
    const std::string& pattern,
    uint64_t num_references,
    uint32_t working_pages,
    uint32_t page_size_bytes,
    uint32_t seed) {
    std::string lower = pattern;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::vector<TraceRecord> trace;

    if (lower == "belady") {
        std::vector<uint64_t> seq = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};
        for (uint64_t p : seq) {
            trace.push_back({'L', p * page_size_bytes, 4});
        }
        return trace;
    }

    if (working_pages == 0) {
        throw std::invalid_argument("working_pages must be > 0");
    }

    trace.reserve(static_cast<size_t>(num_references));
    std::mt19937 rng(seed);

    if (lower == "sequential") {
        for (uint64_t i = 0; i < num_references; ++i) {
            uint64_t page = i % working_pages;
            trace.push_back({'L', page * page_size_bytes, 4});
        }
    } else if (lower == "loop") {
        for (uint64_t i = 0; i < num_references; ++i) {
            uint64_t page = i % working_pages;
            char op = (i % 4 == 0) ? 'S' : 'L';
            trace.push_back({op, page * page_size_bytes, 4});
        }
    } else if (lower == "random") {
        std::uniform_int_distribution<uint64_t> dist(0, working_pages - 1);
        for (uint64_t i = 0; i < num_references; ++i) {
            uint64_t page = dist(rng);
            trace.push_back({'L', page * page_size_bytes, 4});
        }
    } else if (lower == "locality") {
        uint32_t hot_pages = std::max(1u, working_pages / 5);
        std::uniform_int_distribution<int> pct(1, 100);
        std::uniform_int_distribution<uint64_t> hot_dist(0, hot_pages - 1);
        std::uniform_int_distribution<uint64_t> cold_dist(hot_pages, std::max(hot_pages, working_pages - 1));

        for (uint64_t i = 0; i < num_references; ++i) {
            uint64_t page = (pct(rng) <= 80 || working_pages <= 1) ? hot_dist(rng) : cold_dist(rng);
            char op = (i % 5 == 0) ? 'S' : 'L';
            trace.push_back({op, page * page_size_bytes, 4});
        }
    } else {
        throw std::invalid_argument("Unknown synthetic pattern: " + pattern);
    }

    return trace;
}

}