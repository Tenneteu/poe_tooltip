// Cuts rectangles out of everything drawn on the overlay in a frame, no matter which plugin drew it.
//
// All plugins draw into one shared Dear ImGui context. A hook at the end of ImGui::Render, before the frame is sent
// to the graphics card, splits each draw command that touches a hole into the up to four parts around it.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace tip {
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < right() && py < bottom(); }
    bool covers(const Rect& o) const { return o.x >= x - 1 && o.y >= y - 1 && o.right() <= right() + 1 && o.bottom() <= bottom() + 1; }
};

inline void cutCommands(ImDrawList* list, const Rect& hole) {
    ImVector<ImDrawCmd> out;
    bool changed = false;
    for (auto& cmd : list->CmdBuffer) {
        const ImVec4 c = cmd.ClipRect;
        if (cmd.UserCallback || c.x >= hole.right() || c.z <= hole.x || c.y >= hole.bottom() || c.w <= hole.y) { out.push_back(cmd); continue; }
        changed = true;
        auto part = [&](float x0, float y0, float x1, float y1) {
            if (x1 <= x0 || y1 <= y0) return;
            auto p = cmd;
            p.ClipRect = {x0, y0, x1, y1};
            out.push_back(p);
        };
        const float top = std::max(c.y, hole.y), bottom = std::min(c.w, hole.bottom());
        part(c.x, c.y, c.z, top);
        part(c.x, bottom, c.z, c.w);
        part(c.x, top, std::min(c.z, hole.x), bottom);
        part(std::max(c.x, hole.right()), top, c.z, bottom);
    }
    if (changed) list->CmdBuffer.swap(out);
}

// What a list of drawings holds, for the dump files: tells whether someone draws into this context at all.
struct Drawing { std::string name; int viewport = 0, commands = 0, vertices = 0, nearPointer = 0; };

class Mask {
public:
    bool describe = false;
    const ImDrawList* keep = nullptr;   // this plugin's own drawing is not cut
    float px = 0, py = 0;               // the pointer
    std::vector<Drawing> drawings;      // of the last frame, while `describe` is on
    ~Mask() { detach(); }
    // From DrawUI, with the overlay's context current. The holes count for this frame only.
    // `behind`: holes that leave the foreground layer alone. The radar and the other overlays of the game world are drawn
    // below it, prices and other labels that belong to a panel in it.
    void set(ImGuiContext* c, std::vector<Rect> holes, std::vector<Rect> behind = {}) {
        if (c != m_context) { detach(); attach(c); }
        m_holes = std::move(holes); m_behind = std::move(behind);
        m_frame = c->FrameCount;
    }
    void detach() {
        if (!m_context) return;
        ImGui::RemoveContextHook(m_context, m_render);      // not called any more from here on
        ImGui::RemoveContextHook(m_context, m_shutdown);
        m_context = nullptr;
        m_holes.clear(); m_behind.clear();
    }
    bool attached() const { return m_context != nullptr; }

private:
    ImGuiContext* m_context = nullptr;
    ImGuiID m_render = 0, m_shutdown = 0;
    std::vector<Rect> m_holes, m_behind;
    int m_frame = -1;

    void attach(ImGuiContext* c) {
        ImGuiContextHook h;
        h.UserData = this;
        h.Type = ImGuiContextHookType_RenderPost;
        h.Callback = [](ImGuiContext* c, ImGuiContextHook* h) { static_cast<Mask*>(h->UserData)->cut(c); };
        m_render = ImGui::AddContextHook(c, &h);
        // The program may destroy its context before it disables the plugin.
        h.Type = ImGuiContextHookType_Shutdown;
        h.Callback = [](ImGuiContext*, ImGuiContextHook* h) { static_cast<Mask*>(h->UserData)->m_context = nullptr; };
        m_shutdown = ImGui::AddContextHook(c, &h);
        m_context = c;
    }
    void cut(ImGuiContext* c) {
        if (c != m_context || c->FrameCount != m_frame) return;
        if (describe) {
            drawings.clear();
            int v = 0;
            for (auto* viewport : c->Viewports) {
                for (auto* list : viewport->DrawDataP.CmdLists) {
                    Drawing d{list->_OwnerName ? list->_OwnerName : "", v, list->CmdBuffer.Size, list->VtxBuffer.Size, 0};
                    for (auto& x : list->VtxBuffer) d.nearPointer += std::abs(x.pos.x - px) < 400 && std::abs(x.pos.y - py) < 400;
                    drawings.push_back(std::move(d));
                }
                ++v;
            }
        }
        for (auto* viewport : c->Viewports) for (auto* list : viewport->DrawDataP.CmdLists) {
            if (list == keep) continue;
            for (auto& hole : m_holes) cutCommands(list, hole);
            if (!list->_OwnerName || strcmp(list->_OwnerName, "##Foreground")) for (auto& hole : m_behind) cutCommands(list, hole);
        }
    }
};
}
