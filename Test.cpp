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

static int tierTests() {
    CHECK(plain("+39% to [Resistances|Fire Resistance]") == "#% to fire resistance" && plain("# to maximum Life") == plain("+143 to maximum Life"));
    CHECK(plain("[Quality]: <augmented>{+20%}") == "quality: #%" && plain("Adds 1,203 to 40.5 Cold Damage") == "adds # to # cold damage");
    TieredMod life{"Life9", 1, 143, 1, 9, {"# to maximum life"}}, hybrid{"Hybrid", 2, 20, 4, 6, {"# to maximum life", "#% increased armour"}},
              fire{"Fire2", 3, 39, 2, 8, {"#% to fire resistance"}}, weak{"Cold5", 4, 18, 5, 8, {"#% to cold resistance"}}, only{"Rage", 5, 1, 1, 1, {"# to maximum rage"}};
    std::vector<TextLine> lines{{"+39% to [Resistances|Fire Resistance]", 10, 30}, {"+18% to Cold Resistance", 40, 30}, {"+163 to maximum Life", 70, 30}, {"+20% to Fire Resistance", 100, 30}, {"+1 to Maximum Rage", 130, 30}, {"30% increased Armour", 160, 30}};
    auto t = tagsFor(lines, {life, hybrid, fire, weak, only});
    // The value tells which of two equal lines it is. Weak ones and those without a choice get nothing.
    CHECK(t.size() == 2 && t[0].text == "T2" && t[0].y == 10 && t[0].best == 2 && t[1].text == "T1+T4" && t[1].y == 70 && t[1].best == 1);
    t = tagsFor(lines, {life, hybrid, fire, weak, only}, tierBit(5)); CHECK(t.size() == 1 && t[0].text == "T5" && t[0].best == 5);
    t = tagsFor(lines, {life, hybrid, fire, weak, only}, kAllTiers); CHECK(t.size() == 4 && t[3].text == "T4" && t[3].best == 4);
    CHECK(tagsFor(lines, {life, fire, weak}, 0).empty() && tierBit(13) == tierBit(10) && !tierBit(0) && (kAllTiers & tierBit(13)));
    fire.value = 77;                            // unknown: the last line, because implicit modifiers and runes stand above
    t = tagsFor(lines, {fire}); CHECK(t.size() == 1 && t[0].y == 100);
    CHECK(tagsFor({}, {life}).empty() && tagsFor(lines, {}).empty());
    // The item level: places from a dump file, with a rune's box beside the item's.
    std::vector<TextLine> boots{{"Rift Slippers", 6.3f, 33.3f, 397.4f, 241.2f}, {"Sekhema Sandals", 39.6f, 33.3f, 397.4f, 241.2f}, {"[Rune|Rune]", 80, 29.7f, 1162.4f, 59.4f}, {"Boots", 88.2f, 29.7f, 484.7f, 66.6f}, {"[Quality]: <augmented>{+20%}", 117.9f, 29.7f, 438.8f, 158.4f}};
    t = levelTag(boots, 82); CHECK(t.size() == 1 && t[0].text == "iLvl 82" && !t[0].best && t[0].y == 88.2f && t[0].x < 484 && t[0].x > 470);
    CHECK(levelTag(boots, 0).empty() && levelTag({}, 82).empty() && levelTag({boots[0]}, 82)[0].y == 6.3f);
    boots.push_back({"Item Level: <valuedefault>{82}", 147, 29.7f, 440, 150}); CHECK(levelTag(boots, 82).empty());
    // Damage per second: a dagger from a screenshot, 27-82 physical, 28-42 cold, 1.80 attacks.
    std::vector<TextLine> dagger{{"Dragon Song", 6, 33, 340, 210}, {"Midnight Dirk", 39, 33, 340, 210}, {"Dagger", 88, 30, 402, 86}, {"[Physical|Physical] Damage: <augmented>{27-82}", 118, 30, 312, 266}, {"Cold Damage: <rgb(54,100,146)>{28-42}", 148, 30, 333, 224},
        {"[Critical|Critical Hit] Chance: 17.00%", 178, 30, 283, 324}, {"Attacks per Second: <valuedefault>{1.80}", 208, 30, 305, 280}, {"Adds 28 to 42 Cold Damage", 400, 30, 100, 690}};
    t = damageTags(dagger); CHECK(t.size() == 2 && t[0].text == "pDPS 98.1" && t[0].y == 118 && t[0].x < 312 && t[1].text == "eDPS 63.0" && t[1].y == 148 && t[1].best == -1);
    dagger.insert(dagger.begin() + 5, {"Lightning Damage: 1-1.099", 160, 30, 333, 224}); dagger.insert(dagger.begin() + 6, {"Chaos Damage: 10-20", 165, 30, 333, 224});
    t = damageTags(dagger); CHECK(t.size() == 2 && t[1].text == "eDPS 1053.0" && t[1].y == 148);      // together, at the first one, without chaos
    CHECK(damageTags({dagger[0], dagger[3]}).empty() && damageTags({dagger[0], dagger[8]}).empty() && damageTags(boots).empty() && damageTags({}).empty());
    t = damageTags({dagger[0], {"Elemental Damage: <fire>{10-20}, <cold>{30-40}", 100, 30, 345, 200}, dagger[8]}); CHECK(t.size() == 1 && t[0].text == "eDPS 90.0");
    Tiers none("missing"); TieredMod m{"Life9"}; CHECK(none.classOf("x").empty()); none.look("Rings", m); CHECK(!m.tier);
    std::cout << "PASS - modifier tiers\n";
    return 0;
}
static int finderTests() {
    // Sizes and places from the game's dump files.
    const float W = 3440, H = 1440;
    const Rect tile{2575.8f, 998.1f, 70.2f, 70.2f}, tooltip{2313.9f, 673.2f, 594, 324.9f};
    CHECK(belongs(tooltip, tile, W, H));
    CHECK(!belongs({2608.2f, 690.3f, 376.2f, 36.9f}, tile, W, H));      // a panel's hint, far from the item
    CHECK(!belongs({0, 0, W, H}, tile, W, H));
    std::vector<Node> nodes{node(1, {2553, 0, 887, 1440}), node(2, {2560, 797, 873, 351}), node(3, tile), node(4, {2575, 998, 32, 28}), node(5, {2646, 998, 70, 70})};
    for (size_t i = 1; i < nodes.size(); ++i) nodes[i].depth = 2;
    auto u = under(nodes, 2590, 1010, H);
    CHECK(u.size() == 2 && u[0].id == 4 && u[1].id == 3);
    CHECK(under(nodes, 2900, 900, H).empty());                                       // an empty cell belongs to the panel only
    // A stash slot: frame, slot, holder, item and stack size on top of each other. Every one of them must be asked.
    std::vector<Node> slot{node(1, {760.5f, 657, 88.2f, 88.2f}), node(2, {769.5f, 666, 70.2f, 70.2f}), node(3, {769.5f, 666, 70.2f, 70.2f}), node(4, {769.5f, 666, 70.2f, 70.2f}), node(5, {769.5f, 666, 38.7f, 27.9f}), node(6, {760, 650, 90, 90})};
    for (auto& n : slot) n.depth = 15;
    CHECK(under(slot, 788, 677, H).size() == 6);
    std::vector<Node> maps{node(1, {500, 60, 80, 80}), node(2, {520, 80, 90, 90}), node(3, {900, 500, 0, 0}), node(4, {0, 0, W, H})};
    auto m = mapsAt(maps, 540, 100, H);
    CHECK(m.size() == 2 && m[0].id == 1 && mapsAt(maps, 910, 510, H).size() == 1 && mapsAt(maps, 1200, 900, H).empty());
    CHECK(mentions("TREACHEROUS DIG SITE", "Treacherous Dig Site") && !mentions("Augury", "Plantation") && !mentions("x", ""));
    // A window: full-screen layer > window > slot, title, choices. The title reaches out of it, a label elsewhere is not part of it.
    std::vector<Node> win{node(1, {0, 0, W, H}), node(2, {0, 0, W, H}, "", 0), node(3, {1300, 300, 800, 700}, "", 1), node(4, {200, 200, 90, 30}, "", 1), node(5, {1600, 350, 150, 300}, "", 2), node(6, {1350, 250, 700, 60}, "", 2), node(7, {1350, 800, 700, 50}, "", 2)};
    const int depths[] = {0, 1, 2, 2, 3, 3, 3};
    for (size_t i = 0; i < win.size(); ++i) win[i].depth = depths[i];
    std::vector<std::string> said{"", "", "", "Label", "", "The Well of Souls", "+20% to something"};
    auto f = windowAround(win, said, 4, 2, W, H);
    CHECK(f.id == 3 && f.rect.x == 1300 && f.rect.y == 234 && f.rect.right() == 2100 && f.rect.bottom() == 1000);
    CHECK(!windowAround(win, said, 4, 4, W, H).id);
    // A side panel: as high as the screen > book > page > title. The book is what is drawn.
    std::vector<Node> book{node(1, {0, 0, W, H}), node(2, {0, 0, 887, H}, "", 0), node(3, {30, 40, 740, 960}, "", 1), node(4, {60, 150, 660, 760}, "", 2), node(5, {260, 150, 240, 30}, "", 3)};
    for (size_t i = 0; i < book.size(); ++i) book[i].depth = static_cast<int>(i);
    CHECK(panelAround(book, 4, W, H).id == 3 && panelAround(book, 4, W, H).owner == 5);
    book[2].rect = book[3].rect = {}; CHECK(panelAround(book, 4, W, H).id == 2);
    // Large panels, with places from the dump files.
    struct Part { int parent; Rect r; const char* name; const char* text; };
    auto panels = [&](const std::vector<Part>& parts, float w = 3440) {
        std::vector<Node> n{node(1, {0, 0, w, H})};
        for (auto& p : parts) { n.push_back(node(n.size() + 1, p.r, p.name, p.parent)); n.back().depth = n[p.parent].depth + 1; }
        std::vector<uintptr_t> ids;
        for (auto& f : panelsIn(n, [&](size_t i) { return std::string(i ? parts[i - 1].text : ""); }, w, H)) ids.push_back(f.id);
        return ids;
    };
    using Ids = std::vector<uintptr_t>;
    const Rect leftSide{0, 0, 887.4f, 1440}, row{20, 200, 300, 40};
    CHECK(panels({{0, leftSide, "", ""}, {1, {7, 119, 873, 1030}, "", ""}, {2, row, "", "Garukhan Hold"}}) == Ids{2});         // the outermost only
    CHECK(panels({{0, {0, 0, W, H}, "WorldScreen", ""}, {1, leftSide, "", ""}, {2, row, "", "Garukhan Hold"}}) == Ids{3});     // on the Atlas
    CHECK(panels({{0, leftSide, "", ""}, {1, row, "", ""}}).empty());                                                       // always there, empty
    CHECK(panels({{0, leftSide, "", ""}, {1, row, "", "Stash"}, {1, row, "client_area", ""}, {3, row, "stash_control", ""}}).empty());
    CHECK(panels({{0, {3187.8f, 0, 887.4f, 1440}, "quest_selector", "Quests"}}).empty() && panels({{0, {2552.6f, 0, 887.4f, 1440}, "quest_selector", "Quests"}}) == Ids{2});
    CHECK((panels({{0, {522.6f, 104.4f, 1507.5f, 1230.8f}, "", "Reserve Troops"}, {0, {763.3f, 151.2f, 1026, 1137.6f}, "", "I Want"}}) == Ids{2, 3}));
    CHECK(panels({{0, {798.9f, 225, 954.9f, 1005.3f}, "NPCBuyWindow", "Buy or Sell"}, {0, {887.4f, 471.6f, 936, 576}, "chat_box", "Hello"}, {0, {887.4f, 0, 1665.2f, 1440}, "", "Alva"},
                  {0, {0, 0, 2552.6f, 1440}, "", "Alva"}, {0, {2900.7f, 347.4f, 540, 397.8f}, "", "Map Objectives"}, {0, {1187.4f, 422, 630, 995.9f}, "", "Frozen Lake"}}).empty());
    std::vector<Node> bag{node(1, {2552.6f, 0, 887.4f, H}), node(2, {2552.6f, 0, 887.4f, H}, "", 0)}; bag[1].depth = 1;
    CHECK(panelsIn(bag, [](size_t) { return std::string("Inventory"); }, W, H).empty());
    CHECK(panels({{0, {526, 104.4f, 1507.5f, 1230.8f}, "", "Reserve Troops"}}, 2560) == Ids{2});                             // a smaller screen
    // Windows on the Atlas, among what always lies there. Sizes from the dump files, the two windows from screenshots.
    auto onAtlas = [&](std::vector<Part> parts) {
        const std::vector<Part> always{{0, {0, 0, W, H}, "WorldScreen", ""}, {1, {0, 0, 4300, 1800}, "map_control", ""}, {2, {500, 500, 400, 300}, "", "Map"}, {1, {1233.9f, 0, 972, 108}, "header", ""}, {1, {0, 0, W, H}, "vignette", ""},
            {1, {3187.8f, 0, 887.4f, 1440}, "quest_selector", ""}, {6, {3287.7f, 27, 102.6f, 35}, "", "Quests"}, {1, {0, 180, 72, 450}, "", ""}, {8, {-504, 324, 522, 576}, "", "Masters"}, {1, {0, 86, 58, 84}, "favourite_pins_container_frame", ""},
            {1, {1473.5f, 1239.3f, 492.7f, 176.2f}, "", "Troops"}, {0, {0, 471.6f, 936, 576}, "chat_box", "Hello"}, {0, leftSide, "", ""}};
        parts.insert(parts.begin(), always.begin(), always.end());
        std::vector<Node> n{node(1, {0, 0, W, H})};
        for (auto& p : parts) { n.push_back(node(n.size() + 1, p.r, p.name, p.parent)); n.back().depth = n[p.parent].depth + 1; }
        return atlasWindowsIn(n, [&](size_t i) { return std::string(i ? parts[i - 1].text : ""); }, W, H);
    };
    CHECK(onAtlas({}).empty());
    auto a = onAtlas({{10, {0, 90, 790, 500}, "", ""}, {14, {316, 110, 156, 30}, "", "Bookmarks"}});           // new ones start at 14
    CHECK(a.size() == 1 && a[0].id == 15 && a[0].rect.y == 90 && a[0].rect.bottom() == 590 && a[0].rect.right() == 790);
    a = onAtlas({{8, {0, 324, .9f, .9f}, "", ""}, {14, {0, 324, 800, 690}, "", ""}, {15, {276, 290, 250, 30}, "", "Doryani's Science"}, {15, {800, 345, 95, 85}, "", ""}, {15, {300, 324, 400, 2000}, "", ""}});
    CHECK(a.size() == 1 && a[0].rect.x == 0 && a[0].rect.y == 290 && a[0].rect.right() == 895);                 // with its header and tabs
    CHECK(onAtlas({{1, {1187, 422, 630, 996}, "", ""}, {14, {1400, 440, 170, 55}, "", "Frozen Lake"}, {14, {1500, 529, 0, 0}, "conquerors_faction", ""}}).empty());    // the box of the map under the pointer
    a = onAtlas({{1, {1187, 422, 630, 996}, "", ""}, {14, {1187, 422, 630, 996}, "", ""}, {15, {1418, 440, 169, 56}, "", "Frozen Lake"}, {15, {1502, 529, 0, 0}, "conquerors_faction", ""}, {14, {1781, 503, 18, 18}, "", ""}});
    CHECK(a.size() == 1 && a[0].id == 15 && a[0].rect.y == 422 && a[0].rect.h == 996 && a[0].rect.w == 630);     // the window that a click on the map opens
    CHECK(onAtlas({{1, {1187, 422, 630, 496}, "", ""}, {14, {1418, 440, 169, 56}, "", "Recruitment Outpost"}, {14, {1200, 529, 94, 81}, "tower_mod_text_scrollable_frame", ""}}).size() == 1);     // a window with troops
    CHECK(onAtlas({{0, {0, 0, 887.4f, 1440}, "", "Stash"}, {14, {19, 119, 849, 933}, "stash_control", ""}}).empty() && onAtlas({{1, {900, 300, 800, 700}, "", ""}}).empty());
    // A stash tab that scrolls: the page as in the dump files, the list as in a screenshot.
    auto stash = [&](std::vector<Part> parts) {
        const std::vector<Part> tab{{0, {0, 0, 887.4f, 1440}, "", ""}, {1, {7, 119, 873, 1030}, "client_area", ""}, {2, {19, 119, 849, 933}, "stash_control", ""}, {3, {19, 119, 849, 943}, "top_level_tabs", ""}, {4, {19, 165, 849, 849}, "pages_container", ""}, {5, {19, 165, 849, 849}, "", ""}};
        parts.insert(parts.begin(), tab.begin(), tab.end());
        std::vector<Node> n{node(1, {0, 0, W, H})};
        for (auto& p : parts) { n.push_back(node(n.size() + 1, p.r, p.name, p.parent)); n.back().depth = n[p.parent].depth + 1; }
        return scrolledList(n, W, H);
    };
    CHECK(!stash({}).owner && !stash({{6, {23, 169, 842, 842}, "", ""}, {7, {23, 169, 70, 70}, "", ""}}).owner);        // an ordinary tab
    auto s = stash({{6, {37, 250, 770, 755}, "", ""}, {7, {37, -150, 770, 2900}, "", ""}, {8, {37, 1050, 64, 64}, "", ""}});
    CHECK(s.id == 9 && s.owner == 8 && s.rect.y == 250 && s.area.y == -150);
    auto o = outOfView(s.rect, s.area, H);
    CHECK(o.size() == 2 && o[0].bottom() == 250 && o[0].y < -150 && o[1].y == 1005 && o[1].bottom() > 2750 && o[1].x < 34 && o[1].right() < 830);
    s = stash({{6, {37, 250, 64, 64}, "", ""}, {6, {37, 1100, 64, 64}, "", ""}});                                      // only the items tell
    CHECK(!s.id && s.owner == 7 && s.rect.bottom() == 1014 && s.area.y == 165 && s.area.bottom() == 1164 && outOfView(s.rect, s.area, H).size() == 1);
    s = stash({{6, {37, 250, 770, 755}, "", ""}, {7, {37, 250, 770, 755}, "", ""}, {8, {37, 170, 64, 64}, "", ""}, {8, {37, -20, 64, 64}, "", ""}, {8, {37, 300, 64, 64}, "", ""}, {6, {40, 180, 60, 50}, "", ""}});
    CHECK(!s.id && s.owner >= 8 && s.rect.y == 250 && s.area.y == -20);                                       // also above the list, on the buttons
    CHECK(!scrolledList(win, W, H).owner);
    // What always lies on the Atlas. Places from the dump files, what is around them from screenshots.
    auto fixed = [&](std::vector<Part> parts, float w = 3440, float h = 1440) {
        std::vector<Node> n{node(1, {0, 0, w, h})};
        for (auto& p : parts) { n.push_back(node(n.size() + 1, p.r, p.name, p.parent)); n.back().depth = n[p.parent].depth + 1; }
        return fixedOnAtlas(n, w, h);
    };
    const std::vector<Part> hud{{0, {0, 0, W, H}, "WorldScreen", ""}, {1, {0, 0, 4300, 1800}, "map_control", ""}, {2, {5, 700, 60, 60}, "", ""}, {1, {1234, 0, 972, 108}, "header", ""}, {4, {1332, 68, 775, 57}, "act_buttons_layout", ""},
        {1, {3188, 0, 887, 1440}, "quest_selector", ""}, {6, {3334, 184, 108, 891}, "endgame_quick_travel_buttons_container", ""}, {7, {3334, 184, 90, 891}, "", ""}, {8, {3352, 230, 72, 72}, "", ""}, {1, {0, 180, 72, 450}, "", ""}, {10, {9, 270, 108, 108}, "", ""}, {10, {-598, 219, 46, 46}, "", ""},
        {1, {0, 0, W, H}, "conquerors_unit_comp_parent", ""}, {13, {1474, 1239, 493, 176}, "conquerors_unit_comp_w_manage_button", ""}, {14, {1534, 1239, 432, 176}, "", ""}, {0, {0, 0, W, H}, "HUD", ""}, {16, {-68, 1136, 853, 304}, "HUDLeft", ""}, {16, {2655, 1136, 853, 304}, "HUDRight", ""}};
    auto covered = [&](const std::vector<Rect>& r, float x, float y) { return std::any_of(r.begin(), r.end(), [&](auto& q) { return q.contains(x, y); }); };
    const auto lies = fixed(hud);
    for (auto [x, y] : {std::pair{1720.f, 40.f}, {1386.f, 95.f}, {2045.f, 95.f}, {3340.f, 45.f}, {3388.f, 266.f}, {3430.f, 600.f}, {50.f, 324.f}, {1600.f, 1300.f}, {167.f, 1297.f}, {270.f, 1210.f}, {350.f, 1350.f}, {690.f, 1300.f}, {3273.f, 1297.f}, {2957.f, 1300.f}, {2750.f, 1300.f}, {3435.f, 1430.f}}) CHECK(covered(lies, x, y));
    for (auto [x, y] : {std::pair{1720.f, 140.f}, {1300.f, 40.f}, {3350.f, 230.f}, {3300.f, 266.f}, {130.f, 324.f}, {35.f, 730.f}, {290.f, 1165.f}, {450.f, 1200.f}, {3150.f, 1165.f}, {3000.f, 1220.f}, {1720.f, 700.f}, {1200.f, 1380.f}}) CHECK(!covered(lies, x, y));
    auto closed = hud; closed[0].name = ""; CHECK(fixed(closed).empty());
    auto smaller = hud; for (auto& p : smaller) p.r = {p.r.x / 2, p.r.y / 2, p.r.w / 2, p.r.h / 2};                 // half the size: the same at half the place
    const auto half = fixed(smaller, W / 2, H / 2);
    CHECK(half.size() == lies.size()); for (size_t i = 0; i < half.size(); ++i) CHECK(std::abs(half[i].x * 2 - lies[i].x) < .1f && std::abs(half[i].bottom() * 2 - lies[i].bottom()) < .1f);
    std::cout << "PASS - rules for tooltips and windows\n";
    return 0;
}

namespace mock {
std::atomic<int> menu{0}, crash{0}, offset{1432}, pointerX{550}, grid{1}, atlas{0}, rarity{2}, offers{0}, wellItem{1}, wellShown{1}, runes{0}, told{-9}, castles{0}, marks{0}, weapon{0};
const char* const itemPath = "Metadata/Items/Rings/FourRing1";
const char* const modId = "IncreasedLife8";
constexpr uintptr_t root = 0x100000, game = 0x110000, line = 0x120000, hidden = 0x130000, line2 = 0x140000;
constexpr uintptr_t tile = 0x200000, neighbour = tile + 0x800;      // items follow each other in memory
constexpr uintptr_t tipId = 0x300000, stale = 0x310000, hint = 0x320000;
constexpr uintptr_t panel = 0x330000, map1 = 0x340000, map2 = 0x350000, mapTip = 0x360000, mapStale = 0x370000, mapLine = 0x380000, mapLine2 = 0x390000, screen = 0x3a0000, item = 0x3b0000;
constexpr uintptr_t well = 0x3c0000, slot = 0x3d0000, choice = 0x3e0000, title = 0x3f0000, confirm = 0x400000, wellEntity = 0x500000;
constexpr uintptr_t runePanel = 0x410000, runeTitle = 0x420000, runeRow = 0x430000, gem = 0x440000, gemLine = 0x450000, castleList = 0x460000, castle = 0x470000;
int32_t rect(uintptr_t a, float* x, float* y, float* w, float* t) {
    auto set = [&](float l, float o, float b, float e) { *x = l; *y = o; *w = b; *t = e; return 1; };
    switch (a) {
    case root: return set(0, 0, 800, 600);
    case tile: return set(530, 250, 40, 40);
    case neighbour: return set(570, 250, 40, 40);
    case tipId: return set(200, 200, 300, 150);
    case line: return set(222, 215, 256, 30);
    case stale: return set(230, 120, 310, 130);        // the neighbour's last tooltip, still marked as visible
    case hint: return set(600, 300, 150, 30);
    case runePanel: return set(200, 200, 300, 150);
    case castleList: return castles == 4 ? set(0, 0, 800, 600) : castles == 3 ? set(200, 200, 240, 150) : castles == 2 ? set(0, 40, 330, 210) : set(0, 0, 370, 600);
    case castle: return castles == 4 ? set(215, 262, 60, 20) : castles == 3 ? set(200, 120, 240, 300) : set(10, 80, 200, 20);
    case runeTitle: return set(300, 205, 100, 15);
    case runeRow: return set(210, 250, 280, 40);
    case gem: case gemLine: return set(510, 200, 220, 160);
    case well: return set(200, 200, 300, 150);
    case slot: return set(320, 210, 40, 60);
    case choice: return set(220, 280, 260, 20);
    case title: return set(300, 190, 100, 20);
    case confirm: return set(320, 330, 60, 20);
    case panel: case screen: return set(0, 0, 800, 600);
    case map1: return set(540, 255, 30, 30);
    case map2: return set(680, 255, 30, 30);
    case mapTip: case mapLine: return set(200, 200, 300, 150);
    case mapStale: case mapLine2: return set(560, 300, 230, 100);   // left over from the other map
    }
    return 0;
}
HostAbi host(void* imgui) {
    HostAbi h{};
    h.size_bytes = sizeof(h); h.version = PLUGIN_SDK_VERSION; h.imgui_context = imgui;
    h.game.is_in_game = [] { return 1; };
    h.game.is_foreground = [] { return 1; };
    h.game.is_menu_visible = [] { return menu.load(); };
    h.game.get_game_window = [] { return reinterpret_cast<decltype(h.game.get_game_window())>(GetDesktopWindow()); };
    h.game.get_screen_size = [](auto* w, auto* t) { *w = 800; *t = 600; };
    h.inventory.enumerate = [](PsdkInventoryVisitorFn cb, void* u) { InventoryAbi i{}; i.inventory_id = 1; i.grid_valid = grid; i.cell_size = 50; cb(&i, u); };
    h.ui.get_ui_root = [] { return root; };
    h.ui.get_game_ui_root = [] { return game; };
    h.ui.is_visible = [](uintptr_t a) -> int32_t { if (crash) *reinterpret_cast<volatile int*>(8) = 1; return a != hidden && (a != well || (offers && wellShown)) && (a != runePanel || runes) && (a != castleList || castles); };
    h.ui.enumerate_children = [](uintptr_t a, auto cb, void* u) {
        if (a == root) { cb(game, 0, u); cb(hidden, 1, u); cb(tile, 2, u); cb(neighbour, 3, u); cb(well, 4, u); cb(runePanel, 5, u); cb(castleList, 6, u); }
        if (a == castleList) cb(castle, 0, u);
        if (a == runePanel) { cb(runeTitle, 0, u); cb(runeRow, 1, u); }
        if (a == gem) cb(gemLine, 0, u);
        if (a == well) { cb(slot, 0, u); cb(choice, 1, u); cb(title, 2, u); cb(confirm, 3, u); }
        if (a == tipId) cb(line, 0, u);
        if (a == stale || a == hint) cb(line2, 0, u);
        if (a == screen) { cb(panel, 0, u); cb(pointerX < 650 ? mapTip : mapStale, 1, u); }
        if (a == mapTip) cb(mapLine, 0, u);
        if (a == mapStale) cb(mapLine2, 0, u);
    };
    h.ui.compute_screen_rect = rect;
    h.compute_screen_rects = [](const uintptr_t* a, int32_t n, PsdkScreenRectAbi* o) -> int32_t {
        for (int i = 0; i < n; ++i) { o[i] = {}; o[i].ok = rect(a[i], &o[i].x, &o[i].y, &o[i].w, &o[i].h); }
        return n;
    };
    h.ui_get_control_name = [](uintptr_t a, char* b, size_t n) -> size_t { const char* s = a == castleList && castles == 3 ? "stash_control" : a == castleList && castles == 4 ? "WorldScreen" : a == castle && castles == 4 ? "chatButton" : ""; if (b && n > strlen(s)) strcpy_s(b, n, s); return strlen(s); };
    h.ui.get_text = [](uintptr_t a, char* b, size_t n) -> size_t { const char* s = a == castle ? "Garukhan Hold" : a == runeTitle ? "Runeshape Combinations" : a == runeRow ? "Skill Level 20: Verisium Manifestations" : a == gemLine ? "Verisium Manifestations" : a == choice ? "+20% to something" : a == title ? "The Well of Souls" : a == confirm ? "Confirm" : a == mapLine ? "TREACHEROUS DIG SITE" : a == mapLine2 ? "Augury" : a == line && weapon ? "Physical Damage: 10-20\nAttacks per Second: 2.00" : a == line || a == line2 ? "An Audience with the King" : ""; if (b && n > strlen(s)) strcpy_s(b, n, s); return strlen(s) + 1; };
    h.ui.read = [](uintptr_t a, UiElementAbi* o) -> int32_t { *o = {}; if (a == panel) o->parent_addr = screen; if (a == runeTitle) o->parent_addr = runePanel; o->valid = 1; return 1; };
    h.memory.read_string = [](uintptr_t a, char* b, size_t n) -> size_t { auto s = reinterpret_cast<const char*>(a); if (b && n) strcpy_s(b, n, s); return strlen(s) + 1; };
    h.inventory.read_item_path = [](uintptr_t a, char* b, size_t n) -> size_t { if (a != item) return 0; if (b && n) strcpy_s(b, n, itemPath); return strlen(itemPath) + 1; };
    h.inventory.read_item_mods_summary = [](uintptr_t a, ItemModsSummaryAbi* o) -> int32_t { *o = {}; o->valid = a == item; o->is_identified = 1; o->rarity = rarity; o->item_level = 82; return o->valid; };
    h.inventory.enumerate_item_mods_by_entity = [](uintptr_t, PsdkModVisitorFn cb, void* u) { ModAbi m{}; m.id_addr = reinterpret_cast<uintptr_t>(modId); m.value0 = 130; cb(&m, PSDK_MOD_KIND_EXPLICIT, u); };
    h.enumerate_unveil_options = [](PsdkUnveilOptionVisitorFn cb, void* u) -> int32_t {
        if (offers > 0 && cb) { UnveilOptionAbi o{}; o.size_bytes = sizeof(o); o.item_entity = wellEntity; cb(&o, u); }
        return offers;
    };
    // -9: a host that does not know. 1: a skill gem of the Runeshape panel, 2: the item, 3: known, but without a place yet.
    h.get_game_tooltip = [](GameTooltipAbi* o) -> int32_t {
        if (told < 1) return told == -9 ? -1 : told.load();
        const uint32_t size = o->size_bytes; *o = {}; o->size_bytes = size;
        o->kind = told == 2 ? PSDK_TOOLTIP_ITEM : PSDK_TOOLTIP_OTHER; o->flags = told == 3 ? 0 : PSDK_TOOLTIP_HAS_RECT | PSDK_TOOLTIP_HAS_OWNER_RECT;
        o->owner_element = told == 2 ? tile : runeRow; o->tooltip_element = told == 2 ? tipId : gem; o->item_entity = told == 2 ? item : 0;
        rect(o->tooltip_element, &o->x, &o->y, &o->w, &o->h); rect(o->owner_element, &o->owner_x, &o->owner_y, &o->owner_w, &o->owner_h);
        return 1;
    };
    h.atlas.get_panel = [] { return atlas == 0 ? uintptr_t(0) : atlas == 2 ? hidden : panel; };
    h.atlas.enumerate_nodes = [](int32_t, PsdkAtlasNodeVisitorFn cb, void* u) { for (auto id : {map1, map2}) { AtlasNodeAbi n{}; n.ui_addr = id; cb(&n, u); } };
    h.atlas.get_node_name = [](uintptr_t a, char* b, int32_t n) -> int32_t { strcpy_s(b, n, a == map1 ? "Treacherous Dig Site" : "Augury"); return static_cast<int32_t>(strlen(b)); };
    h.memory.read = [](uintptr_t a, void* b, size_t n) -> int32_t {
        const uintptr_t base = a & ~uintptr_t(0xffff);
        if (base < root || base > gemLine || a - base + n > 0x1000) return 0;
        std::vector<uintptr_t> words(0x200);
        words[1] = base;
        if (base == tile) { words[0x100 + 1] = neighbour; words[offset / 8] = tipId; words[0x4E0 / 8] = item; words[0x100 + offset / 8] = stale; }
        if (base == root) words[1512 / 8] = hint;
        if (base == slot && wellItem) words[0x4E0 / 8] = wellEntity;
        memcpy(b, reinterpret_cast<char*>(words.data()) + (a - base), n);
        return 1;
    };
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
    Watcher::tables = dir / "tables";
    CHECK(writeFile(Watcher::tables / "base_index.min.json", R"({"Metadata/Items/Rings/FourRing1": "Rings"})"));
    CHECK(writeFile(Watcher::tables / "Rings.json", R"({"prefixes": [{"text": "An audience with the king", "tiers": [{"tier": 1, "id": "IncreasedLife8"}, {"tier": 2, "id": "IncreasedLife7"}]}]})"));
    Watcher::pointer = [](HWND, POINT& p) { p = {mock::pointerX, 270}; return true; };
    // Another plugin's drawing in all three layers, over the tooltip (200,200 to 500,350) and beside it.
    auto draw = [&](Tooltip& p) {
        ImGui::NewFrame();
        ImGui::GetBackgroundDrawList()->AddRectFilled({210, 100}, {240, 500}, ~0u);
        ImGui::GetForegroundDrawList()->AddRectFilled({260, 100}, {290, 500}, ~0u);
        p.DrawUI();
        ImGui::SetNextWindowPos({310, 100}); ImGui::SetNextWindowSize({50, 400});
        if (mock::marks) {      // a plugin that marks a row in the background layer, with the radar before and after it
            auto* b = ImGui::GetBackgroundDrawList();
            b->AddLine({365, 210}, {395, 340}, ~0u, 3);
            b->AddRectFilled({209, 249}, {491, 291}, IM_COL32(60, 220, 105, 28), 5);
            b->AddRect({209, 249}, {491, 291}, ~0u, 5, 0, 2.2f);
            b->AddRectFilled({494, 250}, {560, 290}, IM_COL32(16, 44, 24, 240), 6);
            b->AddText({496, 262}, ~0u, "0.94");
            b->AddRectFilled({440, 300}, {480, 330}, ~0u, 4);       // a label of the radar
            b->AddLine({440, 255}, {480, 285}, ~0u, 3);             // and its line, over the row
            ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize({800, 600});
            ImGui::Begin("whole", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
            ImGui::GetWindowDrawList()->AddRectFilled({445, 205}, {475, 235}, ~0u); ImGui::End();
            ImGui::SetNextWindowPos({310, 100}); ImGui::SetNextWindowSize({50, 400});
        }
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
        // Settings of a test version: its frame and dump files do not stay switched on.
        CHECK(writeFile(p.file(), R"({"hide": true, "outline": true, "record": true})"));
        p.OnEnable(true);
        CHECK(p.opt.hide && !p.opt.outline && !p.opt.record && !p.watcher.record);
        for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); }
        CHECK(inside() == 0 && beside() == 8 && !lit(300, 197.5f));
        // The tag of the modifier is drawn inside the tooltip, where everything else is hidden.
        auto tagged = [&] { for (float x = 201; x < 221; x += 1) for (float y = 210; y < 240; y += 2) if (lit(x, y)) return true; return false; };
        // The item level is beside the only text, where the T1 is. Its own test follows.
        CHECK(p.opt.level && p.watcher.found()[0].tags.size() == 2 && p.watcher.found()[0].tags[1].text == "iLvl 82");
        p.opt.tiers = false; draw(p); CHECK(tagged() && inside() == 0);
        p.opt.tiers = true; p.opt.level = false; p.apply(); for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); }
        CHECK(p.watcher.found()[0].tags.size() == 1 && p.watcher.found()[0].tags[0].text == "T1" && tagged() && inside() == 0);
        p.opt.tiers = false; p.apply(); draw(p); CHECK(!tagged() && inside() == 0);
        p.opt.tiers = true; p.opt.chosen = tierBit(2) | tierBit(12); p.apply(); for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(!tagged());
        p.SaveSettings(); { std::ifstream in(p.file(), std::ios::binary); CHECK(json::parse(in)["tiers"] == json({2, 10})); }
        p.opt.chosen = kAllTiers; p.apply(); for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(tagged());
        p.opt.chosen = kBestTiers; p.apply(); mock::rarity = 3;           // unique items have no tiers
        for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(!tagged() && inside() == 0);
        p.opt.level = true; p.apply(); for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(tagged() && p.watcher.found()[0].tags.size() == 1);    // but a level
        p.opt.level = false; p.apply(); mock::weapon = 1; for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(tagged() && inside() == 0 && p.watcher.found()[0].tags.size() == 1 && p.watcher.found()[0].tags[0].text == "pDPS 30.0");
        p.opt.damage = false; draw(p); CHECK(!tagged()); p.apply(); for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(p.watcher.found()[0].tags.empty()); mock::weapon = 0; p.opt.damage = true;
        p.opt.level = false; p.apply(); p.SaveSettings(); { std::ifstream in(p.file(), std::ios::binary); CHECK(json::parse(in)["show_item_level"] == false); }
        mock::rarity = 2; for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); } CHECK(tagged());
        p.watcher.dumpIn(100000); draw(p); draw(p);        // the pointer already rests, so the first file follows at once: have the drawings listed before
        p.opt.outline = p.opt.record = true; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { draw(p); Sleep(10); } return done(); };
        CHECK(until([&] { return inside() == 0; }) && beside() == 8 && lit(300, 197.5f));   // hidden inside, kept beside, framed
        CHECK(until([&] { return p.watcher.written() > 0; }));
        std::filesystem::path file;
        for (auto& e : std::filesystem::directory_iterator(dir / "dumps")) file = e.path();
        { std::ifstream in(file, std::ios::binary); auto j = json::parse(in, nullptr, false);
          CHECK(j.is_object() && j["elements"].size() == 4 && j["found"].size() == 1 && j["under"].size() == 1 && j["under"][0]["parts"][1]["text"] == "An Audience with the King" && j["at_pointer"].size() == 3 && j["at_pointer"].dump().find("An Audience with the King") != std::string::npos && j["drawings"].size() >= 2); }
        auto only = [&](uintptr_t id) { auto f = p.watcher.found(); return f.size() == 1 && f[0].id == id; };
        CHECK(only(mock::tipId));                                    // not the neighbour's old one as well
        mock::menu = 1; draw(p); CHECK(inside() == 4); mock::menu = 0;
        CHECK(until([&] { return inside() == 0; }));
        mock::pointerX = 700; draw(p); CHECK(inside() == 4 && beside() == 8);              // gone in the same frame
        for (int i = 0; i < 60; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 && p.holes == 0); }  // empty space: nothing, however long
        mock::pointerX = 590; CHECK(until([&] { return only(mock::stale); }));             // now the neighbour is hovered
        mock::pointerX = 550; CHECK(until([&] { return only(mock::tipId) && inside() == 0; }));
        mock::grid = 0; CHECK(until([&] { return inside() == 4; })); mock::grid = 1;
        CHECK(until([&] { return inside() == 0; }));
        p.opt.hide = false; draw(p); CHECK(inside() == 4); p.opt.hide = true;
        mock::crash = 1; CHECK([&] { for (int i = 0; i < 300 && !p.watcher.faults(); ++i) Sleep(10); return p.watcher.faults() > 0; }()); mock::crash = 0;
        CHECK(until([&] { return inside() == 0; }));
        p.opt.outline = false;
        p.OnDisable();
        CHECK(!p.watcher.running() && !p.mask.attached());
        draw(p); CHECK(inside() == 4);
        p.OnEnable(true); CHECK(!p.opt.outline && p.opt.record && p.opt.chosen == kBestTiers);
        p.opt.chosen = tierBit(1) | tierBit(3); p.SaveSettings(); p.OnDisable(); p.opt = {}; p.OnEnable(true); CHECK(p.opt.chosen == 5); p.opt.chosen = kBestTiers;
        p.opt.outline = true; p.SaveSettings(); p.OnDisable();       // a chosen frame survives a restart or an update
        p.opt = {}; p.OnEnable(true); CHECK(p.opt.outline && p.opt.hide);
        CHECK(until([&] { return inside() == 0; }));
        ImGui::DestroyContext(imgui);                   // the program closes first
        CHECK(!p.mask.attached());
    }
    {   // The game does not keep a tooltip where it is expected: nothing else is taken for one, and it works again right after.
        mock::offset = 1448;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        for (int i = 0; i < 80; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 && p.watcher.found().empty()); }
        mock::offset = 1432;
        for (int i = 0; i < 300 && inside(); ++i) { Sleep(10); draw(p); }
        CHECK(inside() == 0 && p.watcher.found()[0].id == mock::tipId);
        p.OnDisable(); ImGui::DestroyContext(c);
    }
    {   // Maps on the Atlas, no bag open.
        mock::grid = 0; mock::atlas = 1; mock::pointerX = 550;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        CHECK(until([&] { return inside() == 0; }) && beside() == 8 && p.watcher.found()[0].id == mock::mapTip);
        const int before = p.watcher.written(); p.watcher.dumpIn(0);
        CHECK(until([&] { return p.watcher.written() > before; }));
        std::filesystem::path file;
        for (auto& e : std::filesystem::directory_iterator(dir / "dumps")) file = std::max(file, e.path());
        { std::ifstream in(file, std::ios::binary); auto j = json::parse(in, nullptr, false);
          CHECK(j.is_object() && j["atlas"]["maps"].size() == 1 && j["atlas"]["maps"][0]["name"] == "Treacherous Dig Site"); }
        mock::pointerX = 620;               // between the maps: nothing, although the box is still marked as visible
        for (int i = 0; i < 40; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 && p.holes == 0); }
        mock::pointerX = 690; CHECK(until([&] { auto f = p.watcher.found(); return f.size() == 1 && f[0].id == mock::mapStale; }) && inside() == 4);
        mock::pointerX = 550; CHECK(until([&] { return inside() == 0; }));
        mock::atlas = 2; CHECK(until([&] { return inside() == 4; }));       // the Atlas was closed
        p.OnDisable(); ImGui::DestroyContext(c); mock::grid = 1; mock::atlas = 0;
    }
    {   // The Well of Souls, no bag open and the pointer elsewhere.
        mock::grid = 0; mock::pointerX = 700;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        for (int i = 0; i < 60; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 && !p.watcher.window().id); }
        mock::offers = 1; CHECK(until([&] { return inside() == 0; }) && beside() == 8 && p.watcher.window().id == mock::well);
        mock::wellShown = 0; draw(p); CHECK(inside() == 4);                                 // closed: gone in the same frame
        mock::wellShown = 1; CHECK(until([&] { return inside() == 0; }));
        mock::menu = 1; draw(p); CHECK(inside() == 4); mock::menu = 0;
        CHECK(until([&] { return inside() == 0; }));
        mock::offers = 0; CHECK(until([&] { return inside() == 4 && !p.watcher.window().id; }));
        mock::wellItem = 0; mock::offers = -1; CHECK(until([&] { return inside() == 0; }) && beside() == 8);    // by its title
        p.opt.hide = false; draw(p); CHECK(inside() == 4);
        p.OnDisable(); ImGui::DestroyContext(c); CHECK(!p.watcher.window().id);
        mock::grid = 1; mock::offers = 0; mock::wellItem = 1;
    }
    {   // Runeshape Combinations: the foreground layer, where prices are, stays.
        mock::grid = 0; mock::pointerX = 700;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        for (int i = 0; i < 30; ++i) { draw(p); Sleep(10); CHECK(inside() == 4); }
        mock::runes = 1; CHECK(until([&] { return inside() == 3; }) && !lit(225, 270) && lit(335, 270) && lit(275, 270) && lit(415, 270) && beside() == 8 && p.watcher.found().empty());
        mock::runes = 0; draw(p); CHECK(inside() == 4); CHECK(until([&] { return !p.watcher.panel().id; }));
        const auto from = GetTickCount64(); mock::runes = 1; CHECK(until([&] { return inside() == 3; }) && GetTickCount64() - from < 600);     // known by now
        // What marks a row stays, with its text. The radar goes, whether it was drawn before or after it.
        mock::marks = 1; draw(p);
        CHECK(lit(380, 249) && lit(300, 291)); CHECK(lit(497, 255) && lit(530, 270)); CHECK(!lit(225, 230)); CHECK(!lit(368, 224)); CHECK(!lit(460, 315)); CHECK(!lit(460, 220));
        size_t shapes = 0; for (auto* dl : ImGui::GetDrawData()->CmdLists) if (!strcmp(dl->_OwnerName, "##Background")) for (auto& c : dl->CmdBuffer) shapes += c.ClipRect.x >= 200 && c.ClipRect.z <= 500 && c.ClipRect.y >= 200 && c.ClipRect.w <= 350;
        CHECK(shapes == 1);                                         // the marks in one piece, and nothing after them
        mock::marks = 0;
        p.opt.hide = false; draw(p); CHECK(inside() == 4);
        p.OnDisable(); ImGui::DestroyContext(c); CHECK(!p.watcher.panel().id);
        mock::grid = 1; mock::runes = 0;
    }
    {   // The castle list, a panel that only its shape tells: hidden from top to bottom but for the foreground, and kept beside it.
        mock::grid = 0; mock::pointerX = 700;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        for (int i = 0; i < 50; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 && beside() == 8 && p.watcher.panels().empty()); }
        mock::castles = 1; CHECK(until([&] { return inside() == 3; }) && beside() == 6 && lit(275, 150) && lit(415, 450) && !lit(225, 450) && lit(335, 150));
        mock::castles = 0; draw(p); CHECK(inside() == 4 && beside() == 8); CHECK(until([&] { return p.watcher.panels().empty(); }));
        mock::castles = 1; CHECK(until([&] { return inside() == 3; }));
        mock::menu = 1; draw(p); CHECK(inside() == 4); mock::menu = 0;
        CHECK(until([&] { return inside() == 3; }));
        p.opt.hide = false; draw(p); CHECK(inside() == 4);
        // A small window: only on the Atlas.
        p.opt.hide = true; mock::castles = 2; mock::pointerX = 620; for (int i = 0; i < 60; ++i) { draw(p); Sleep(10); } CHECK(lit(225, 150) && p.watcher.panels().empty());
        mock::atlas = 1; CHECK(until([&] { return !lit(225, 150); }) && lit(225, 270) && lit(275, 150) && lit(335, 150));
        mock::atlas = 0; CHECK(until([&] { return lit(225, 150); }));
        p.OnDisable(); ImGui::DestroyContext(c); CHECK(p.watcher.panels().empty());
        mock::grid = 1; mock::castles = 0;
    }
    {   // A stash tab that scrolls: both shared layers are cut above and below what is shown, windows are not.
        mock::grid = 0; mock::pointerX = 620; mock::castles = 3;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        CHECK(until([&] { return !lit(275, 150); }) && inside() == 4 && lit(275, 110) && !lit(275, 400) && lit(275, 450) && !lit(225, 150) && !lit(415, 400) && lit(335, 150) && lit(335, 400));
        mock::menu = 1; draw(p); CHECK(beside() == 8); mock::menu = 0;
        mock::castles = 0; draw(p); CHECK(beside() == 8);
        p.OnDisable(); ImGui::DestroyContext(c); CHECK(!p.watcher.list().owner); mock::grid = 1;
    }
    {   // What always lies on the Atlas: only the Atlas overlay is cut there, and only while the Atlas is open.
        mock::grid = 0; mock::pointerX = 620; mock::castles = 4;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        for (int i = 0; i < 60; ++i) { draw(p); Sleep(10); CHECK(inside() == 4); }
        mock::atlas = 1; CHECK(until([&] { return !lit(225, 270); }) && inside() == 3 && beside() == 8 && lit(225, 255) && lit(225, 290) && lit(212, 270));
        mock::menu = 1; draw(p); CHECK(inside() == 4); mock::menu = 0; CHECK(until([&] { return inside() == 3; }));
        p.opt.hide = false; draw(p); CHECK(inside() == 4); p.opt.hide = true; draw(p); CHECK(inside() == 3);
        mock::atlas = 0; CHECK(until([&] { return inside() == 4; }) && p.watcher.fixed().rects.empty());
        p.OnDisable(); ImGui::DestroyContext(c); mock::grid = 1; mock::castles = 0;
    }
    {   // The Rumours table over the box of a map: it stays with its text in every layer of the Atlas overlay, map names and lines go.
        mock::grid = 0; mock::pointerX = 550; mock::castles = 4;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        int layer = 0; bool table = true;
        auto frame = [&] {
            ImGui::NewFrame();
            auto* b = ImGui::GetBackgroundDrawList();
            b->AddLine({150, 190}, {520, 360}, IM_COL32(20, 20, 20, 255), 2.5f);        // a dark route line, as large as a table
            b->AddRectFilled({205, 320}, {290, 344}, IM_COL32(10, 10, 10, 230), 5); b->AddText({210, 325}, ~0u, "Ice Cave");
            ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize({800, 600});
            ImGui::Begin(layer == 3 ? "someone else" : "##AtlasRumours", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
            auto* t = layer == 0 ? b : layer == 1 ? ImGui::GetForegroundDrawList() : ImGui::GetWindowDrawList();
            if (table) {
                t->AddRectFilled({300, 215}, {440, 260}, IM_COL32(13, 18, 28, 240), 6); t->AddRect({300, 215}, {440, 260}, ~0u, 6);
                t->AddLine({306, 232}, {434, 232}, ~0u); t->AddText({306, 217}, ~0u, "Rumours: 5"); t->AddText({306, 238}, ~0u, "D  Oil");
            }
            b->AddRectFilled({380, 300}, {460, 324}, IM_COL32(10, 10, 10, 230), 5);     // a name drawn after it
            ImGui::End();
            p.DrawUI(); ImGui::Render();
        };
        auto until = [&](auto done) { frame(); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); frame(); } return done(); };
        for (int i = 0; i < 30; ++i) { frame(); Sleep(10); } CHECK(lit(370, 250) && lit(230, 330));
        mock::atlas = 1;
        for (layer = 0; layer < 3; ++layer) {
            CHECK(until([&] { return !lit(230, 330) && !lit(400, 312) && !p.watcher.fixed().rects.empty() && lit(370, 250); }));
            CHECK(lit(303, 220) && lit(420, 232) && lit(436, 256) && !lit(335, 275) && lit(160, 194.6f));
            for (auto* dl : ImGui::GetDrawData()->CmdLists) for (auto& cmd : dl->CmdBuffer) CHECK(!cmd.UserCallbackData);
        }
        layer = 3; frame(); CHECK(!lit(370, 250));                                      // no table of the Atlas overlay
        layer = 0; table = false; frame(); CHECK(!lit(370, 250) && !lit(230, 330));
        p.OnDisable(); ImGui::DestroyContext(c); mock::grid = 1; mock::castles = 0; mock::atlas = 0;
    }
    {   // Cutting many holes shape by shape: what is left is what was there, but for the holes.
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {3440, 1440}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        std::vector<Rect> holes; for (int i = 0; i < 12; ++i) for (int k = 0; k < 11; ++k) holes.push_back({200.f + i * 230 + (k - 5) * (k - 5), 300.f + k * 8, 80.f - 2 * (k - 5) * (k - 5), 8});
        holes.push_back({230, 340, 300, 60});           // some lie over each other
        ImGui::NewFrame();
        auto* b = ImGui::GetBackgroundDrawList();
        for (int i = 0; i < 40; ++i) { b->AddLine({i * 80.f, 0}, {3400 - i * 70.f, 700}, ~0u, 2); b->AddRectFilled({i * 85.f, 280.f + i % 7 * 20}, {i * 85.f + 60, 300.f + i % 7 * 20}, ~0u, 4); b->AddText({i * 85.f, 285.f + i % 7 * 20}, ~0u, "Defiled Village"); }
        ImGui::Render();
        std::vector<char> before; for (float y = 203; y < 480; y += 3.7f) for (float x = 101; x < 1200; x += 5.3f) before.push_back(lit(x, y));
        cutShapes(b, holes);
        size_t i = 0, wrong = 0, gone = 0;
        for (float y = 203; y < 480; y += 3.7f) for (float x = 101; x < 1200; x += 5.3f, ++i) {
            const bool hole = std::any_of(holes.begin(), holes.end(), [&](auto& r) { return r.contains(x, y); });
            wrong += lit(x, y) != (before[i] && !hole); gone += before[i] && hole;
        }
        CHECK(!wrong); CHECK(gone > 100); CHECK(b->CmdBuffer.Size < 2500);
        // As much as an Atlas full of labels. The time is that of one frame.
        ImGui::NewFrame(); b = ImGui::GetBackgroundDrawList();
        for (int i = 0; i < 600; ++i) { b->AddRectFilled({i * 97 % 3400 + 0.f, i * 53 % 1400 + 0.f}, {i * 97 % 3400 + 90.f, i * 53 % 1400 + 22.f}, ~0u); b->AddText({i * 97 % 3400 + 0.f, i * 53 % 1400 + 0.f}, ~0u, "Defiled Village"); b->AddLine({i * 97 % 3400 + 0.f, i * 53 % 1400 + 0.f}, {i * 97 % 3400 + 300.f, i * 53 % 1400 + 200.f}, ~0u, 2); }
        ImGui::Render();
        const int vertices = b->VtxBuffer.Size; LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
        cutShapes(b, holes); QueryPerformanceCounter(&t1);
        std::cout << vertices << " vertices, " << holes.size() << " holes: " << (t1.QuadPart - t0.QuadPart) * 1000. / f.QuadPart << " ms, " << b->CmdBuffer.Size << " commands\n";
        ImGui::DestroyContext(c);
    }
    {   // The host says which tooltip is up: no bag open, any pointer, gone in the same frame.
        mock::grid = 0; mock::pointerX = 700; mock::told = 0;
        auto* c = ImGui::CreateContext(); ImGui::GetIO().DisplaySize = {800, 600}; ImGui::GetIO().IniFilename = nullptr; ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        HostAbi h2 = mock::host(c);
        Tooltip p; PluginSDK_AttachHost(&p, &h2, reinterpret_cast<const char*>(dir.u8string().c_str())); p.OnEnable(true);
        p.opt = {}; p.apply();
        auto until = [&](auto done) { draw(p); for (int i = 0; i < 400 && !done(); ++i) { Sleep(10); draw(p); } return done(); };
        draw(p); CHECK(inside() == 4);
        mock::told = 2; draw(p); CHECK(inside() == 0 && beside() == 8 && p.holes == 1);
        CHECK(until([&] { auto f = p.watcher.found(); return f.size() == 1 && f[0].told && f[0].tags.size() == 2; }));
        draw(p); bool tag = false; for (float x = 201; x < 221; x += 1) for (float y = 210; y < 240; y += 2) tag |= lit(x, y);
        CHECK(tag && p.holes == 1);
        mock::told = 0; draw(p); CHECK(inside() == 4 && p.holes == 0);
        mock::told = 1; draw(p); CHECK(p.holes == 1 && inside() == 4);
        mock::told = 3; draw(p); CHECK(p.holes == 0);
        mock::told = 0; mock::grid = 1; mock::pointerX = 550; for (int i = 0; i < 60; ++i) { draw(p); Sleep(10); CHECK(inside() == 4 || i < 10); }   // its "nothing" counts, whatever the item holds
        const int before = p.watcher.written(); p.watcher.dumpIn(0); CHECK(until([&] { return p.watcher.written() > before; }));
        mock::told = -1; CHECK(until([&] { return inside() == 0; }));       // unreadable: found the old way
        p.OnDisable(); ImGui::DestroyContext(c); mock::told = -9;
    }
    Tooltip old; HostAbi oldHost = h; oldHost.size_bytes = 16;
    PluginSDK_AttachHost(&old, &oldHost, ""); old.OnEnable(true); old.DrawUI(); old.DrawSettings(); old.OnDisable();
    CHECK(!old.watcher.running());

    auto dll = LoadLibraryW(L"poe_tooltip.dll");
    CHECK(dll);
    for (auto name : {"CreatePlugin", "DestroyPlugin", "PluginSDK_AttachHost", "PluginSDK_BindImGui", "PluginSDK_GetInfo"}) CHECK(GetProcAddress(dll, name));
    auto info = reinterpret_cast<const PluginInfoAbi* (*)()>(GetProcAddress(dll, "PluginSDK_GetInfo"))();
    CHECK(std::string(info->id) == "poe_tooltip" && std::string(info->version) == "1.2.2");
    FreeLibrary(dll);
    std::cout << "PASS - hiding, tooltips told by the host, Atlas, Well of Souls, Runeshape Combinations, large panels, scrolled stash tab, fixed interface of the Atlas, menu, dump file, read failure, disable, shutdown order, older host and DLL exports\n";
    return 0;
}
int main() { return tierTests() || finderTests() || pluginTests(); }
