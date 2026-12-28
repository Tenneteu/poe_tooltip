// Simulated data only. Nothing here reads the game.
#include "poe_tooltip.cpp"
#include <iostream>
#define CHECK(x) if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " << #x << std::endl; return 1; }

static bool lit(float x, float y) {
    for (auto* dl : ImGui::GetDrawData()->CmdLists) for (auto& c : dl->CmdBuffer) {
        if (x < c.ClipRect.x || y < c.ClipRect.y || x >= c.ClipRect.z || y >= c.ClipRect.w) continue;
        for (unsigned i = 0; i < c.ElemCount; i += 3) {
            ImVec2 v[3];
            for (int k = 0; k < 3; ++k) v[k] = dl->VtxBuffer[c.VtxOffset + dl->IdxBuffer[c.IdxOffset + i + k]].pos;
            if (ImTriangleContainsPoint(v[0], v[1], v[2], {x, y})) return true;
        }
    }
    return false;
}
static Node node(uintptr_t id, Rect r, const char* name = "", int parent = -1) { Node n; n.id = id; n.rect = r; n.ok = true; n.name = name; n.parent = parent; return n; }

static int finderTests() {
    const float W = 2560, H = 1440;
    Finder f;
    std::vector<Node> base{node(1, {0, 0, W, H}), node(2, {1700, 100, 800, 1200}, "InventoryPanel")};
    auto tipNode = node(3, {1500, 500, 500, 200});
    CHECK(f.update(base, 2100, 750, W, H, 1000, true).empty());
    auto with = base; with.push_back(tipNode);
    CHECK(f.update(with, 2100, 750, W, H, 1030, true).empty());              // the pointer only just came to rest
    auto r = f.update(with, 2100, 750, W, H, 1100, true);
    CHECK(r.size() == 1 && r[0].id == 3 && !r[0].named);
    CHECK(f.update(with, 2100, 750, W, H, 1140, false).empty());             // guessing is off
    CHECK(f.update(with, 1700, 1100, W, H, 1300, true).empty());             // it stayed when the pointer left: a panel
    CHECK(f.update(with, 2100, 750, W, H, 1500, true).empty());
    CHECK(f.update(base, 2100, 750, W, H, 1600, true).empty());
    CHECK(f.update(with, 2100, 750, W, H, 1700, true).size() == 1);          // closed and shown again
    auto named = with; named.push_back(node(4, {900, 500, 500, 200}, "ItemTooltip")); named.push_back(node(5, {910, 510, 200, 50}, "tooltip_header"));
    r = f.update(named, 2100, 750, W, H, 1800, true);
    CHECK(r.size() == 1 && r[0].id == 4 && r[0].named);                      // a name wins, inner parts are dropped
    f.reset();
    CHECK(f.update(with, 2100, 750, W, H, 2000, true).empty() && f.update(with, 2100, 750, W, H, 2200, true).empty());   // already there at the start
    f.reset(); f.update({base[0]}, 2100, 750, W, H, 3000, true);
    auto panel = base; panel.push_back(node(6, {1750, 900, 700, 300}, "", 1));
    f.update(panel, 2100, 750, W, H, 3040, true);
    CHECK(f.update(panel, 2100, 750, W, H, 3200, true).empty());             // a bag that opens under the pointer
    CHECK(f.update({node(1, {0, 0, W, H}, "TooltipLayer")}, 5, 5, W, H, 4000, true).empty());   // full screen: never
    std::cout << "PASS - finding tooltips\n";
    return 0;
}

namespace mock {
std::atomic<int> menu{0}, tipOn{1}, crash{0};
constexpr uintptr_t root = 0x1000, game = 0x2000, tipId = 0x3000, line = 0x4000, hidden = 0x5000;
HostAbi host(void* imgui) {
    HostAbi h{};
    h.size_bytes = sizeof(h); h.version = PLUGIN_SDK_VERSION; h.imgui_context = imgui;
    h.game.is_in_game = [] { return 1; };
    h.game.is_foreground = [] { return 1; };
    h.game.is_menu_visible = [] { return menu.load(); };
    h.game.get_game_window = [] { return reinterpret_cast<decltype(h.game.get_game_window())>(GetDesktopWindow()); };
    h.game.get_screen_size = [](auto* w, auto* t) { *w = 800; *t = 600; };
    h.ui.get_ui_root = [] { return root; };
    h.ui.get_game_ui_root = [] { return game; };
    h.ui.is_visible = [](uintptr_t a) -> int32_t { if (crash) *reinterpret_cast<volatile int*>(8) = 1; return a == tipId ? tipOn.load() : a != hidden; };
    h.ui.enumerate_children = [](uintptr_t a, auto cb, void* u) { if (a == root) { cb(game, 0, u); cb(tipId, 1, u); cb(hidden, 2, u); } if (a == tipId) cb(line, 0, u); };
    h.ui.compute_screen_rect = [](uintptr_t a, float* x, float* y, float* w, float* t) -> int32_t { if (a != tipId) return 0; *x = 200; *y = 200; *w = 300; *t = 150; return 1; };
    h.compute_screen_rects = [](const uintptr_t* a, int32_t n, PsdkScreenRectAbi* o) -> int32_t { for (int i = 0; i < n; ++i) { o[i] = {}; if (a[i] == tipId) { o[i].x = 200; o[i].y = 200; o[i].w = 300; o[i].h = 150; o[i].ok = 1; } } return n; };
    h.ui_get_control_name = [](uintptr_t a, char* b, size_t n) -> size_t { const char* s = a == tipId ? "ItemTooltip" : ""; if (b && n > strlen(s)) strcpy_s(b, n, s); return strlen(s); };
    h.ui.get_text = [](uintptr_t a, char* b, size_t n) -> size_t { const char* s = a == line ? "An Audience with the King" : ""; if (b && n > strlen(s)) strcpy_s(b, n, s); return strlen(s) + 1; };
    return h;
}
}
static int pluginTests() {
    auto dir = std::filesystem::current_path() / L"plugin-t\u00e4st";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    auto* imgui = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {800, 600}; io.IniFilename = nullptr; io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    static HostAbi h = mock::host(imgui);
    // Another plugin's drawing in all three layers, over the tooltip (200,200 to 500,350) and beside it.
    auto draw = [&](Tooltip& p) {
        ImGui::NewFrame();
        ImGui::GetBackgroundDrawList()->AddRectFilled({210, 100}, {240, 500}, ~0u);
        ImGui::GetForegroundDrawList()->AddRectFilled({260, 100}, {290, 500}, ~0u);
        p.DrawUI();
        ImGui::SetNextWindowPos({310, 100}); ImGui::SetNextWindowSize({50, 400});
        ImGui::Begin("other", nullptr, ImGuiWindowFlags_NoDecoration); ImGui::End();
        ImGui::GetForegroundDrawList()->AddRectFilled({400, 100}, {430, 500}, ~0u);        // drawn after this plugin
        if (mock::menu) { ImGui::Begin("menu"); p.DrawSettings(); ImGui::End(); }
        ImGui::Render();
    };
    const float xs[] = {225, 275, 335, 415};
    auto inside = [&] { int n = 0; for (float x : xs) n += lit(x, 270); return n; };
    auto beside = [&] { int n = 0; for (float x : xs) n += lit(x, 150) + lit(x, 450); return n; };
    {
        Tooltip p;
        PluginSDK_AttachHost(&p, &h, reinterpret_cast<const char*>(dir.u8string().c_str()));
        p.OnEnable(true);
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { draw(p); Sleep(10); } return done(); };
        CHECK(until([&] { return inside() == 0; }) && beside() == 8 && lit(300, 197.5f));   // hidden inside, kept beside, framed
        CHECK(until([&] { return p.watcher.written() > 0; }));
        std::filesystem::path file;
        for (auto& e : std::filesystem::directory_iterator(dir / "dumps")) file = e.path();
        { std::ifstream in(file, std::ios::binary); auto j = json::parse(in, nullptr, false);
          CHECK(j.is_object() && j["elements"].size() == 4 && j["found"].size() == 1 && j["found"][0]["named"] == true && j["elements"][3]["text"] == "An Audience with the King"); }
        mock::menu = 1; draw(p); CHECK(inside() == 4); mock::menu = 0;
        CHECK(until([&] { return inside() == 0; }));
        mock::tipOn = 0; draw(p); CHECK(inside() == 4 && beside() == 8); mock::tipOn = 1;       // gone in the same frame
        CHECK(until([&] { return inside() == 0; }));
        p.opt.hide = false; draw(p); CHECK(inside() == 4); p.opt.hide = true;
        mock::crash = 1; CHECK([&] { for (int i = 0; i < 300 && !p.watcher.faults(); ++i) Sleep(10); return p.watcher.faults() > 0; }()); mock::crash = 0;
        CHECK(until([&] { return inside() == 0; }));
        p.opt.outline = false;
        p.OnDisable();
        CHECK(!p.watcher.running() && !p.mask.attached());
        draw(p); CHECK(inside() == 4);
        p.OnEnable(true); CHECK(!p.opt.outline);
        CHECK(until([&] { return inside() == 0; }));
        ImGui::DestroyContext(imgui);                   // the program closes first
        CHECK(!p.mask.attached());
    }
    Tooltip old; HostAbi oldHost = h; oldHost.size_bytes = 16;
    PluginSDK_AttachHost(&old, &oldHost, ""); old.OnEnable(true); old.DrawUI(); old.DrawSettings(); old.OnDisable();
    CHECK(!old.watcher.running());

    auto dll = LoadLibraryW(L"poe_tooltip.dll");
    CHECK(dll);
    for (auto name : {"CreatePlugin", "DestroyPlugin", "PluginSDK_AttachHost", "PluginSDK_BindImGui", "PluginSDK_GetInfo"}) CHECK(GetProcAddress(dll, name));
    auto info = reinterpret_cast<const PluginInfoAbi* (*)()>(GetProcAddress(dll, "PluginSDK_GetInfo"))();
    CHECK(std::string(info->id) == "poe_tooltip" && std::string(info->version) == "0.1.0");
    FreeLibrary(dll);
    std::cout << "PASS - hiding, menu, dump file, read failure, disable, shutdown order, older host and DLL exports\n";
    return 0;
}
int main() { return finderTests() || pluginTests(); }
