#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

struct Input { int64_t frame; bool down; bool p2; int button; int64_t orig = 0; };

// Reads an slc3 replay. Returns false on anything it does not understand.
inline bool decode(std::vector<uint8_t> const& b, std::vector<Input>& out) {
    out.clear();
    auto num = [&](size_t p, int n) {
        uint64_t x = 0;
        for (int i = n - 1; i >= 0; --i) x = x << 8 | b[p + i];
        return x;
    };
    if (b.size() < 40 || std::memcmp(b.data(), "SLC3RPLY", 8) != 0) return false;
    double tps; uint64_t raw = num(10, 8); std::memcpy(&tps, &raw, 8);
    size_t start = 10 + num(8, 2);
    if (tps != 240.0 || start + 21 > b.size()) return false;
    size_t end = start + 12 + num(start + 4, 8), p = start + 20;
    if (num(start, 4) != 1 || end != b.size() - 1) return false;
    size_t count = num(start + 12, 8);
    int64_t frame = 0;
    while (p + 2 <= end) {
        unsigned h = num(p, 2); p += 2;
        if (h >> 14) return false;  // repeat or special entries
        size_t w = size_t(1) << ((h >> 12) & 3), n = size_t(1) << ((h >> 8) & 15);
        if (p + w * n > end) return false;
        for (size_t i = 0; i < n; ++i, p += w) {
            uint64_t x = num(p, int(w));
            frame += int64_t(x >> 4);
            bool down = x & 1, p2 = x & 2;
            int button = (x >> 2) & 3;
            if (button) out.push_back({frame, down, p2, button});
            else {  // quick click: press and release
                out.push_back({frame, true, p2, 1});
                out.push_back({frame, false, p2, 1});
            }
        }
    }
    return p == end && out.size() == count;
}

// Only presses move: 1..max frames from ITS OWN recorded frame. Releases stay where they were recorded.
// The only limit: the same button's presses and releases stay in order.
inline std::vector<Input> jitter(std::vector<Input> in, int max, std::mt19937& rng, bool zero = false) {
    for (int key = 0; key < 8; ++key) {
        std::vector<size_t> t;
        for (size_t i = 0; i < in.size(); ++i)
            if ((in[i].button * 2 + in[i].p2) == key) t.push_back(i);
        int64_t prev = -1, prevOrig = -1;
        for (size_t i = 0; i < t.size(); ++i) {
            int64_t& frame = in[t[i]].frame;
            int64_t orig = frame;
            if (in[t[i]].down) {
                int64_t lo = prev + (orig > prevOrig ? 1 : 0), hi = INT64_MAX;
                if (i + 1 < t.size()) {
                    int64_t next = in[t[i + 1]].frame;
                    hi = next - (next > orig ? 1 : 0);
                }
                std::vector<int64_t> ok;
                for (int d = -max; d <= max; ++d)
                    if ((zero || d) && orig + d >= lo && orig + d <= hi) ok.push_back(orig + d);
                if (!ok.empty()) frame = ok[rng() % ok.size()];  // otherwise no room: leave it
            }
            prev = frame;
            prevOrig = orig;
        }
    }
    std::stable_sort(in.begin(), in.end(), [](Input const& a, Input const& b) { return a.frame < b.frame; });
    return in;
}
