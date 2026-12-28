// Cuts rectangles out of everything drawn on the overlay in a frame, no matter which plugin drew it.
//
// All plugins draw into one shared Dear ImGui context. A hook at the end of ImGui::Render, before the frame is sent
// to the graphics card, splits each draw command that touches a hole into the up to four parts around it.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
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

class Mask {
public:
    ~Mask() { detach(); }
    // From DrawUI, with the overlay's context current. The holes count for this frame only.
    void set(ImGuiContext* c, std::vector<Rect> holes) {
        if (c != m_context) { detach(); attach(c); }
        m_holes = std::move(holes);
        m_frame = c->FrameCount;
    }
    void detach() {
        if (!m_context) return;
        ImGui::RemoveContextHook(m_context, m_render);      // not called any more from here on
        ImGui::RemoveContextHook(m_context, m_shutdown);
        m_context = nullptr;
        m_holes.clear();
    }
    bool attached() const { return m_context != nullptr; }

private:
    ImGuiContext* m_context = nullptr;
    ImGuiID m_render = 0, m_shutdown = 0;
    std::vector<Rect> m_holes;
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
        for (auto* viewport : c->Viewports) for (auto* list : viewport->DrawDataP.CmdLists) for (auto& hole : m_holes) cutCommands(list, hole);
    }
};
}
