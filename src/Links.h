// Finds a tooltip that is not part of the visible interface tree: the hovered element points to it in memory.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Finder.h"
#include <cstring>
#include <functional>
#include <unordered_set>

namespace tip {
struct Link {
    uintptr_t from = 0, id = 0;     // the element that was searched, and the element it points to
    int offset = 0, second = -1;    // second: offset inside an object in between, -1 without one
};
using ReadMemory = std::function<bool(uintptr_t, void*, size_t)>;

class Links {
public:
    // Every interface element holds its own address at a fixed place. Learned from elements that are known.
    int selfOffset = -1;
    void learn(const std::vector<Node>& nodes, const ReadMemory& read) {
        if (selfOffset >= 0) return;
        std::unordered_map<int, int> votes;
        int asked = 0;
        for (auto& n : nodes) {
            uintptr_t words[32]{};
            if (asked >= 8) break;
            if (!read(n.id, words, sizeof(words))) continue;
            ++asked;
            for (int i = 0; i < 32; ++i) if (words[i] == n.id) ++votes[i * 8];
        }
        for (auto& [offset, count] : votes) if (asked >= 2 && count == asked && (selfOffset < 0 || offset < selfOffset)) selfOffset = offset;
    }
    bool isElement(uintptr_t v, const ReadMemory& read) const {
        uintptr_t self = 0;
        return selfOffset >= 0 && address(v) && read(v + selfOffset, &self, sizeof(self)) && self == v;
    }
    // Elements that `from` points to and that `known` does not hold, directly or through one object in between.
    std::vector<Link> search(uintptr_t from, const std::unordered_set<uintptr_t>& known, const ReadMemory& read, bool deep) const {
        std::vector<Link> out;
        if (selfOffset < 0) return out;
        std::unordered_set<uintptr_t> seen{from};
        std::vector<std::pair<uintptr_t, int>> objects;
        each(from, 0x1800, read, [&](uintptr_t v, int offset) {
            if (known.count(v) || !seen.insert(v).second) return;
            if (isElement(v, read)) out.push_back({from, v, offset, -1});
            else if (offset < 0x800) objects.push_back({v, offset});
        });
        if (deep) for (auto& [object, first] : objects)
            each(object, 0x100, read, [&](uintptr_t v, int offset) {
                if (out.size() < 200 && !known.count(v) && seen.insert(v).second && isElement(v, read)) out.push_back({from, v, first, offset});
            });
        return out;
    }

private:
    static bool address(uintptr_t v) { return v >= 0x10000 && v < 0x7fffffff0000 && !(v & 7); }
    template <class F> static void each(uintptr_t base, int size, const ReadMemory& read, F&& f) {
        for (int at = 0; at < size; at += 0x100) {
            uintptr_t words[32];
            if (!read(base + at, words, sizeof(words))) return;
            for (int i = 0; i < 32; ++i) if (address(words[i])) f(words[i], at + i * 8);
        }
    }
};
}
