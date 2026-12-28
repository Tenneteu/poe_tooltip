// Finds the tooltip among the game's interface elements.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Mask.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace tip {
struct Node {
    uintptr_t id = 0;
    int parent = -1, index = 0, depth = 0;      // parent: position in the list, index: position among its siblings
    bool ok = false;                            // the rectangle is usable
    Rect rect;
    std::string name;
};
struct Found {
    uintptr_t id = 0;
    Rect rect;
    bool named = false;     // by its name
    bool linked = false;    // the hovered element points to it; neither: guessed from how it behaves
};
inline std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}
// k: 1 at a screen height of 1440.
inline bool tooltipSized(const Node& n, float screenW, float screenH) {
    const float k = screenH / 1440;
    return n.ok && n.rect.w >= 110 * k && n.rect.h >= 34 * k && n.rect.w <= screenW * .6f && n.rect.h <= screenH &&
           n.rect.x < screenW && n.rect.y < screenH && n.rect.right() > 0 && n.rect.bottom() > 0;
}
inline float distance(const Rect& r, float x, float y) {
    return std::hypot(std::max({r.x - x, 0.f, x - r.right()}), std::max({r.y - y, 0.f, y - r.bottom()}));
}

class Finder {
public:
    void reset() { m_seen.clear(); m_first = true; m_restX = m_restY = -1e6f; }
    // nodes: the visible elements. guess: also accept an unnamed element that appears beside a resting pointer.
    std::vector<Found> update(const std::vector<Node>& nodes, float px, float py, float w, float h, uint64_t now, bool guess) {
        const float k = h / 1440;
        if (std::hypot(px - m_restX, py - m_restY) > 8 * k) { m_restX = px; m_restY = py; m_restAt = now; }
        std::vector<Found> named, guessed;
        std::unordered_map<uintptr_t, Seen> seen;
        for (auto& n : nodes) {
            const auto old = m_seen.find(n.id);
            const bool fresh = old == m_seen.end();
            Seen s = fresh ? Seen{px, py, m_first} : old->second;
            // A tooltip goes away with the pointer. What stays is a panel, until it is closed and opened again.
            if (std::hypot(px - s.x, py - s.y) > 260 * k) s.panel = true;
            seen[n.id] = s;
            if (!tooltipSized(n, w, h)) continue;
            if (lower(n.name).find("tooltip") != std::string::npos) { named.push_back({n.id, n.rect, true, false}); continue; }
            if (guess && !s.panel && !freshParentIsPanel(nodes, n, seen) && now - m_restAt >= 60 && n.rect.h >= 60 * k && !n.rect.contains(px, py) && distance(n.rect, px, py) < 160 * k)
                guessed.push_back({n.id, n.rect, false, false});
        }
        m_seen = std::move(seen);
        m_first = false;
        return outer(named.empty() ? guessed : named);
    }

private:
    struct Seen { float x, y; bool panel; };        // where the pointer was when it appeared
    std::unordered_map<uintptr_t, Seen> m_seen;
    bool m_first = true;
    float m_restX = -1e6f, m_restY = -1e6f;
    uint64_t m_restAt = 0;

    // A part of a new panel that holds the pointer is not a tooltip.
    static bool freshParentIsPanel(const std::vector<Node>& nodes, const Node& n, const std::unordered_map<uintptr_t, Seen>& seen) {
        for (int p = n.parent; p >= 0; p = nodes[p].parent) {
            auto it = seen.find(nodes[p].id);
            if (it != seen.end() && !it->second.panel && nodes[p].ok && nodes[p].rect.h > 0 && nodes[p].rect.contains(it->second.x, it->second.y)) return true;
        }
        return false;
    }
    // Drops rectangles inside other ones.
    static std::vector<Found> outer(std::vector<Found> all) {
        std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.rect.w * a.rect.h > b.rect.w * b.rect.h; });
        std::vector<Found> out;
        for (auto& f : all) if (std::none_of(out.begin(), out.end(), [&](auto& o) { return o.rect.covers(f.rect); })) out.push_back(f);
        if (out.size() > 6) out.resize(6);
        return out;
    }
};
}
