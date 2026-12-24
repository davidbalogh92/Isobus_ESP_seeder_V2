// Az ISOBUS alkalmazásréteg tiszta függvényeinek unit tesztjei: TC geometria,
// DDOP felépítés minden gépváltozatra, VT szövegkódolás, geometria-vázlat választás.
#include "aux_n.hpp"
#include "aux_label_protocol.h"
#include "ext_display.hpp"
#include "wifi_service.hpp"
#include "keya.hpp"
#include "pool_scaler.hpp"
#include "seeder_app.hpp"
#include "seeder_implement.hpp"
#include "device_description.hpp"   // AgIsoImplementBase: a teljes DDOP építője
#include "vt_ui.hpp"
#include "vt_sink.hpp"
#include "seeder/vt_ids.hpp"

#include "isobus/isobus/isobus_device_descriptor_object_pool.hpp"
#include "seeder/vt_scale.hpp"
#include "isobus/utility/system_timing.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <chrono>
#include <memory>
#include <thread>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace seeder;

namespace {
int g_failures = 0;
int g_checks = 0;
std::vector<std::pair<const char *, std::function<void()>>> &registry() {
    static std::vector<std::pair<const char *, std::function<void()>>> r;
    return r;
}
struct Reg {
    Reg(const char *n, std::function<void()> f) { registry().emplace_back(n, std::move(f)); }
};
#define TEST(name)                      \
    static void name();                 \
    static Reg reg_##name(#name, name); \
    static void name()
#define CHECK(cond)                                                       \
    do {                                                                  \
        ++g_checks;                                                       \
        if (!(cond)) {                                                    \
            ++g_failures;                                                 \
            std::printf("  HIBA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)
#define CHECK_NEAR(a, b, tol)                                                                         \
    do {                                                                                              \
        ++g_checks;                                                                                   \
        const double va = (a), vb = (b);                                                              \
        if (std::fabs(va - vb) > (tol)) {                                                             \
            ++g_failures;                                                                             \
            std::printf("  HIBA %s:%d: %s = %.4f, várt %.4f (±%.4f)\n", __FILE__, __LINE__, #a, va, vb, \
                        static_cast<double>(tol));                                                    \
        }                                                                                             \
    } while (0)

} // namespace

TEST(geometry_mounted) {
    Settings s = default_settings();
    s.hitch_type = 0;
    s.geo_b_m = 1.5f;
    s.geo_y_m = 0.2f;
    normalize(s);
    const auto g = app::make_geometry(s);
    CHECK(g.connector == agiso::Connector::ThreePointMounted);
    CHECK(g.connectorX_mm == 0);
    CHECK(g.boomX_mm == -1500);
    CHECK(g.boomY_mm == 200);
    CHECK(!g.pivotX_mm);
}

TEST(geometry_trailed_drawbar) {
    Settings s = default_settings();
    s.hitch_type = 2;
    s.geo_b_m = 4.0f;
    s.geo_c_m = 3.0f;
    normalize(s);
    const auto g = app::make_geometry(s);
    CHECK(g.connector == agiso::Connector::Drawbar);
    CHECK(g.connectorX_mm == 3000);   // vonópont a tengely előtt
    CHECK(g.boomX_mm == -1000);       // csoroszlyák 1 m-rel a tengely mögött
    CHECK(!g.pivotX_mm);
}

TEST(geometry_steering_drawbar_has_pivot) {
    Settings s = default_settings();
    s.hitch_type = 1;
    s.geo_a_m = 1.0f;
    s.geo_b_m = 2.0f;
    s.geo_c_m = 3.0f;
    normalize(s);
    const auto g = app::make_geometry(s);
    CHECK(g.connector == agiso::Connector::ThreePointSemiMounted);
    CHECK(g.pivotX_mm == 3000);
    CHECK(g.connectorX_mm == 4000);
    CHECK(g.boomX_mm == 1000);
}

TEST(connector_types) {
    CHECK(static_cast<int>(app::connector_type_for(0)) == 3);
    CHECK(static_cast<int>(app::connector_type_for(1)) == 2);
    CHECK(static_cast<int>(app::connector_type_for(2)) == 1);
    CHECK(static_cast<int>(app::connector_type_for(3)) == 4);
    CHECK(static_cast<int>(app::connector_type_for(4)) == 8);
    CHECK(static_cast<int>(app::connector_type_for(99)) == 3);   // ismeretlen → hárompont
}

TEST(sections_left_to_right) {
    Settings s = default_settings();       // 6 m, 2 szakasz, 3 + 3 m
    normalize(s);
    auto g = app::make_geometry(s);
    CHECK(g.sections.size() == 2);
    CHECK(g.sections[0].width_mm == 3000 && g.sections[1].width_mm == 3000);
    // aszimmetrikus: 2,5 + 3,5 m (az Y eltolást az alap számolja ebből, balról jobbra)
    s.sec_w1 = 2.5f;
    normalize(s);
    g = app::make_geometry(s);
    CHECK(g.sections[0].width_mm == 2500 && g.sections[1].width_mm == 3500);
    CHECK(g.width_mm() == 6000);
}

TEST(single_section_full_width) {
    Settings s = default_settings();
    s.section_count = 1;
    normalize(s);
    const auto g = app::make_geometry(s);
    CHECK(g.sections.size() == 1);
    CHECK(g.sections[0].width_mm == 6000);
    // első/hátsó soros két adagoló: egy szakasz
    s = default_settings();
    s.meter_layout = 1;
    normalize(s);
    CHECK(app::make_geometry(s).sections.size() == 1);
}

TEST(section_control_only_with_tc_as_source) {
    Settings s = default_settings();
    s.tc_sec = 1;
    s.sec_src = 1;
    CHECK(app::make_geometry(s).sectionControl);
    s.sec_src = 2;   // AgOpenGPS szakaszol: a TC-nek nem ajánljuk fel
    CHECK(!app::make_geometry(s).sectionControl);
}

namespace {
/// egy vetőgép az AgIsoImplementBase szemével, busz nélkül
struct ImplementRig {
    app::Shared shared;
    app::AuxN aux{[](std::uint16_t, std::uint8_t) {}};
    app::SeederImplement implement{shared, aux, {}};
    explicit ImplementRig(Settings s) {
        normalize(s);
        shared.core.load(s, Persistent{});
        static const std::uint8_t POOL[256] = {};
        implement.set_pools({POOL, sizeof(POOL)}, {POOL, sizeof(POOL)});
    }
    std::vector<std::uint8_t> ddop(const char *lang) {
        std::vector<std::uint8_t> bytes;
        const auto pool = agiso::build_device_description(implement, isobus::NAME(0x123456789ABCDEFull), lang);
        if (!pool || !pool->generate_binary_object_pool(bytes)) bytes.clear();
        return bytes;
    }
};
} // namespace

TEST(implement_complete_for_all_variants) {
    for (int drive = 0; drive <= 1; ++drive)
        for (int meters = 1; meters <= 2; ++meters)
            for (int sections = 1; sections <= 2; ++sections)
                for (int hitch = 0; hitch < 5; ++hitch)
                    for (int sec = 0; sec <= 1; ++sec)
                        for (int geo = 0; geo <= 1; ++geo) {
                            Settings s = default_settings();
                            s.drive_type = drive;
                            s.meter_count = meters;
                            s.section_count = sections;
                            s.hitch_type = hitch;
                            s.tc_sec = sec;
                            s.tc_geo = geo;
                            ImplementRig rig(s);
                            // az alap ezt nézi meg induláskor: minden kötelező adat megvan-e
                            const auto missing = agiso::ImplementRuntime::check(rig.implement);
                            CHECK(missing.empty());
                            for (const auto &m : missing) std::printf("  hiányzik: %s\n", m.c_str());
                            CHECK(!rig.ddop("hu").empty());
                            CHECK(!rig.ddop("en").empty());
                        }
}

TEST(ddop_repeatable_and_translated) {
    ImplementRig rig(default_settings());
    const auto hu = rig.ddop("hu"), en = rig.ddop("en");
    auto contains = [](const std::vector<std::uint8_t> &b, const std::string &t) {
        return std::search(b.begin(), b.end(), t.begin(), t.end()) != b.end();
    };
    CHECK(hu == rig.ddop("hu"));
    CHECK(contains(hu, "Vetosor") && contains(hu, "Adagolo 2"));
    CHECK(contains(en, "Boom") && !contains(en, "Vetosor") && !contains(en, "Adagolo"));
}

TEST(rates_only_with_a_motor) {
    Settings s = default_settings();
    s.tc_enable = s.tc_geo = 1;
    s.drive_type = 0;
    ImplementRig ground(s);
    CHECK(ground.implement.capabilities().groundDrive && ground.implement.capabilities().rateChannels == 0);
    CHECK(!ground.implement.tc_write(1000, 6, 15000));
    s.drive_type = 1;
    ImplementRig electric(s);
    CHECK(!electric.implement.capabilities().groundDrive && electric.implement.capabilities().rateChannels == 2);
    CHECK(electric.implement.tc_write(1000, 6, 15000));
    CHECK(!electric.implement.tc_write(2, 6, 15000));   // nem adagoló
}

TEST(ground_drive_needs_permission) {
    // talajhajtás: engedély nélkül a kuplung old, akkor is, ha a gép lent van és halad
    app::Shared shared;
    Settings s = default_settings();
    s.drive_type = 0;
    s.clutch_lift = 1;   // „nem old” kiemeléskor
    s.speed_src = 3;
    normalize(s);
    shared.core.load(s, Persistent{});
    TickInputs in;
    in.work_contact = true;
    for (int i = 0; i < 20; ++i) shared.core.tick(in);
    CHECK(shared.core.outputs().clutch_drive[0]);
    in.permission = false;
    shared.core.tick(in);
    CHECK(!shared.core.outputs().clutch_drive[0] && !shared.core.outputs().clutch_drive[1]);
}

TEST(joystick_left_on_is_no_press) {
    Settings s = default_settings();
    app::Shared shared;
    shared.core.load(s, Persistent{});
    int actions = 0;
    app::AuxN aux([&](std::uint16_t, std::uint8_t) { ++actions; });
    app::SeederImplement implement(shared, aux, {});
    agiso::AuxEvent e;
    e.functionId = vt::AUX_MASTER;
    e.value1 = 1;
    implement.on_aux_event(e);   // bekapcsolva maradt gomb ismételt állapota
    CHECK(actions == 0);
    e.activated = true;
    implement.on_aux_event(e);
    CHECK(actions == 1);
    e.activated = false;
    implement.on_aux_event(e);   // ugyanaz a lenyomás ismételve
    CHECK(actions == 1);
}

TEST(latin1_conversion) {
    CHECK(app::vt_latin1("Árvíztűrő tükörfúrógép", 64) == std::string("\xC1rv\xEDzt\xFBr\xF5 t\xFCk\xF6rf\xFAr\xF3g\xE9p"));
    CHECK(app::vt_latin1("ŐŰ", 8) == std::string("\xD5\xDB"));
    CHECK(app::vt_latin1("abcdef", 3) == "abc");                  // levágás karakterre
    CHECK(app::vt_latin1("a – b", 16) == "a - b");                // gondolatjel
    CHECK(app::vt_latin1("€", 4) == "?");                         // nincs Latin-1-ben
    CHECK(app::vt_latin1(nullptr, 4).empty());
    CHECK(app::vt_latin1("", 4).empty());
}

TEST(geo_picture_choice) {
    CHECK(app::geo_picture(0, 1.0f, 0.0f) == 0);
    CHECK(app::geo_picture(1, 4.0f, 3.0f) == 1);   // kerék a csoroszlyák előtt
    CHECK(app::geo_picture(1, 2.0f, 3.0f) == 2);
    CHECK(app::geo_picture(2, 4.0f, 3.0f) == 3);
    CHECK(app::geo_picture(4, 2.0f, 3.0f) == 4);
}

// ------------------------------------------------------------------ pool méretezés (HD12 javítás)
namespace {
// lang: 0 magyar, 1 angol pool (azonos objektumok, nyelvenként saját méretezési tábla)
std::vector<std::uint8_t> load_pool(int lang = 0) {
    std::ifstream f(lang ? SEEDER_POOL_FILE_EN : SEEDER_POOL_FILE, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
std::uint16_t rd16(const std::vector<std::uint8_t> &v, std::uint32_t o) {
    return static_cast<std::uint16_t>(v[o] | (v[o + 1] << 8));
}
// a softkey gyerekek: a kép (w×h × kf) a gomb közepén, és a gombon belül
bool keys_fit(const std::vector<std::uint8_t> &p, const vt::PoolTables &tab, unsigned kw, unsigned kh, int &n) {
    const float kf = static_cast<float>(std::min(kw, kh)) / 80.0f;
    bool ok = true;
    n = 0;
    for (std::uint32_t i = 0; i < tab.scale_count; ++i) {
        const auto &e = tab.scale[i];
        if (e.kind != vt::SC_KEY_CHILD || !e.w) continue;
        ++n;
        const int x = rd16(p, e.offset), y = rd16(p, e.offset + 2);
        const float w = e.w * kf, h = e.h * kf;
        if (x + w > kw + 0.5f || y + h > kh + 0.5f) ok = false;
        if (std::abs(x - (kw - w) / 2.0f) > 1.0f || std::abs(y - (kh - h) / 2.0f) > 1.0f) ok = false;
    }
    return ok;
}
} // namespace

TEST(pool_scaler_basic_120x80) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        const auto pool = load_pool(lang);
        CHECK(pool.size() > 1000);
        if (pool.size() < 1000) continue;
        app::ScaleTarget t;
        t.mask_px = 400;
        t.key_w = 120;
        t.key_h = 80;
        const auto out = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
        CHECK(out.size() == pool.size());
        int n = 0;
        CHECK(keys_fit(out, tab, 120, 80, n));
        CHECK(n > 20);
        // a maszk tartalma 400 px-en változatlan, a képszélesség 60 marad
        for (std::uint32_t i = 0; i < tab.scale_count; ++i) {
            const auto &e = tab.scale[i];
            if (e.kind == vt::SC_MASK_U16 || e.kind == vt::SC_MASK_I16 || e.kind == vt::SC_FONT)
                CHECK(rd16(out, e.offset) == rd16(pool, e.offset));
            if (e.kind == vt::SC_KEY_PIC_W) CHECK(rd16(out, e.offset) == e.w);
        }
    }
}

TEST(pool_scaler_hd12_square_keys) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        const auto pool = load_pool(lang);
        CHECK(pool.size() > 1000);
        if (pool.size() < 1000) continue;
        app::ScaleTarget t;
        t.mask_px = 480;
        t.key_w = 80;
        t.key_h = 80;
        const auto out = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
        int n = 0;
        CHECK(keys_fit(out, tab, 80, 80, n));
        bool any_mask = false;
        for (std::uint32_t i = 0; i < tab.scale_count; ++i) {
            const auto &e = tab.scale[i];
            if (e.kind == vt::SC_KEY_PIC_W) CHECK(rd16(out, e.offset) == e.w);   // 80/80 → nem nő
            if (e.kind == vt::SC_MASK_U16 && rd16(pool, e.offset) == 100) {
                CHECK(rd16(out, e.offset) == 120);                                 // ×1,2
                any_mask = true;
            }
        }
        CHECK(any_mask);
    }
}

TEST(pool_scaler_small_and_wide_keys) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        const auto pool = load_pool(lang);
        CHECK(pool.size() > 1000);
        if (pool.size() < 1000) continue;
        for (auto kw : {60u, 64u, 100u, 140u}) {
            for (auto kh : {48u, 60u, 64u, 100u}) {
                app::ScaleTarget t;
                t.mask_px = 600;
                t.key_w = kw;
                t.key_h = kh;
                const auto out = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
                int n = 0;
                CHECK(keys_fit(out, tab, kw, kh, n));
                for (std::uint32_t i = 0; i < tab.scale_count; ++i) {
                    const auto &e = tab.scale[i];
                    if (e.kind == vt::SC_KEY_PIC_W)
                        CHECK(rd16(out, e.offset) == static_cast<std::uint16_t>(std::lround(e.w * std::min(kw, kh) / 80.0)));
                }
            }
        }
    }
}

TEST(pool_scaler_invalid_sizes_fall_back) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        const auto pool = load_pool(lang);
        CHECK(pool.size() > 1000);
        if (pool.size() < 1000) continue;
        app::ScaleTarget t;
        t.mask_px = 0;   // ismeretlen: tervezési méret
        t.key_w = 0;
        t.key_h = 0;
        const auto out = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
        int n = 0;
        CHECK(keys_fit(out, tab, 80, 80, n));
        // túl rövid pool: változatlan másolat, nincs túlírás
        const auto shortp = app::scale_pool(pool.data(), 100, tab, t);
        CHECK(shortp.size() == 100 && std::memcmp(shortp.data(), pool.data(), 100) == 0);
    }
}

TEST(pool_scaler_fonts) {
    using app::scale_font;
    CHECK(scale_font(3, 1.0f, nullptr) == 3);              // 12×16 marad
    CHECK(scale_font(3, 2.0f, nullptr) == 6);              // 24×32
    CHECK(scale_font(5, 1.2f, nullptr) == 5);              // 16×24 → 19×29-ig: 16×24 a legnagyobb
    CHECK(scale_font(6, 0.5f, nullptr) == 3);              // 24×32 fele: 12×16
    CHECK(scale_font(2, 0.5f, nullptr) == 0);              // semmi sem fér: legkisebb
    // nem támogatott méret helyett a kisebb támogatott
    auto only_small = [](std::uint8_t c) { return c <= 3; };
    CHECK(scale_font(6, 1.0f, only_small) == 3);
    CHECK(scale_font(20, 1.0f, nullptr) == 20);            // érvénytelen kód változatlan
}

// --------------------------------------------------------------------------- virtuális terminál
namespace {
std::string vt_json(app::SeederApp &a) { return a.virtual_vt_json(); }
bool has(const std::string &s, const std::string &needle) { return s.find(needle) != std::string::npos; }
void run_app(app::SeederApp &a, float seconds) {
    for (int k = 0; k < static_cast<int>(seconds / 0.05f); ++k) a.update(0.05f, app::HwInputs{});
}
} // namespace

TEST(virtual_terminal_without_can) {
    // CAN / ISOBUS indítása nélkül is működik a virtuális terminál (Windows-program)
    app::Shared shared;
    {
        Settings st = default_settings();
        st.drive_type = 1;
        st.speed_src = 3;
        normalize(st);
        shared.core.load(st, Persistent{});
    }
    app::SeederApp a(shared);
    run_app(a, 0.5f);
    std::string j = vt_json(a);
    CHECK(has(j, "\"mask\":" + std::to_string(vt::DM_MAIN)));
    CHECK(has(j, std::string("\"pool\":\"") + vt::POOL_VERSION_HU + "\""));
    // softkey: Beállítások (elengedéskor hat) → menü
    CHECK(a.virtual_vt_event("key", vt::K_MENU, 1, 0));
    CHECK(a.virtual_vt_event("key", vt::K_MENU, 0, 0));
    run_app(a, 0.3f);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_MENU)));
    // vissza, majd vetés BE a VT softkey-jével
    a.virtual_vt_event("key", vt::K_BACK, 0, 0);
    a.virtual_vt_event("key", vt::K_MASTER, 0, 0);
    run_app(a, 0.3f);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().master);
    }
    CHECK(has(vt_json(a), "\"" + std::to_string(vt::OP_K_MASTER) + "\":" + std::to_string(vt::PIC_K_MASTER[1])));
    // beviteli mező: paraméter (munkaszélesség, 0,01 m lépés) a virtuális terminálról
    const auto pid = static_cast<std::uint16_t>(vt::VT_INPUT_BASE + P_width_m);
    CHECK(a.virtual_vt_event("num", pid, 0, 450));
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(std::fabs(shared.core.settings().width_m - 4.5f) < 1e-3f);
    }
    CHECK(has(vt_json(a), "\"" + std::to_string(pid) + "\":450"));
    CHECK(!a.virtual_vt_event("rossz", 1, 0, 0));
}

TEST(virtual_screen_json_escapes_latin1) {
    app::VirtualScreen v(1000);
    v.string_value(11000, std::string("\xC1rv\xEDzt\xFBr\xF5 \"t\xFCk\xF6rf\xFAr\xF3g\xE9p\""));
    const auto j = v.json("SD00000");
    CHECK(has(j, "\"11000\":\"\u00c1rv\u00edzt\u00fbr\u00f5 \\\"t") || has(j, "\"11000\":\"\xC3\x81rv"));
    const auto ver = v.version();
    v.numeric(5, 7);
    v.numeric(5, 7);   // azonos érték: a verzió csak egyszer nő
    CHECK(v.version() == ver + 1);
}

TEST(pool_scaler_vt2_replaces_aux_objects) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        const auto pool = load_pool(lang);
        CHECK(tab.aux_count == sizeof(vt::AUX_FUNCTIONS) / sizeof(vt::AUX_FUNCTIONS[0]));
        if (pool.size() < 1000) continue;
        app::ScaleTarget t;
        const auto vt3 = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
        t.aux_objects = false;
        const auto vt2 = app::scale_pool(pool.data(), static_cast<std::uint32_t>(pool.size()), tab, t);
        CHECK(vt2.size() == pool.size());
        for (std::uint32_t i = 0; i < tab.aux_count; ++i) {
            const auto &a = tab.aux[i];
            CHECK(vt3[a.offset + 2] == 31);
            CHECK(rd16(vt3, a.offset) == vt::AUX_FUNCTIONS[i].id);
            CHECK(vt2[a.offset + 2] == 22);                       // String Variable
            CHECK(rd16(vt2, a.offset) == vt::AUX_FUNCTIONS[i].id); // az azonosító marad
            CHECK(rd16(vt2, a.offset + 3) == a.len - 5u);
        }
        // a többi bájt változatlan
        std::size_t diff = 0;
        for (std::size_t i = 0; i < vt2.size(); ++i) diff += vt2[i] != vt3[i];
        CHECK(diff <= tab.aux_count * 12u);
    }
}

TEST(pool_scaler_chunks_match_whole_pool) {
    for (int lang = 0; lang < 2; ++lang) {   // magyar és angol pool
        const vt::PoolTables &tab = vt::POOL_TABLES[lang];
        // a feltöltés darabonként méretez (PSRAM nélkül nincs hely a teljes másolatnak): bármilyen darabolás
        // pontosan az egészben méretezett poolt adja
        const auto pool = load_pool(lang);
        if (pool.size() < 1000) continue;
        const auto size = static_cast<std::uint32_t>(pool.size());
        std::vector<app::ScaleTarget> targets(3);
        targets[0].mask_px = 480, targets[0].key_w = 60, targets[0].key_h = 60;
        targets[1].mask_px = 800, targets[1].key_w = 120, targets[1].key_h = 80, targets[1].aux_objects = false;
        targets[2].mask_px = 240, targets[2].key_w = 64, targets[2].key_h = 48;
        targets[2].font_supported = [](std::uint8_t c) { return c <= 4; };
        for (const auto &t : targets) {
            const auto whole = app::scale_pool(pool.data(), size, tab, t);
            CHECK(whole.size() == pool.size());
            CHECK(whole != pool);   // tényleg méretezett
            for (std::uint32_t step : {1u, 3u, 7u, 112u, 1785u}) {
                std::vector<std::uint8_t> got(size), buf(step);
                bool ok = true;
                for (std::uint32_t off = 0; off < size; off += step) {
                    const std::uint32_t n = std::min(step, size - off);
                    ok = ok && app::scale_pool_range(pool.data(), size, tab, t, off, n, buf.data());
                    std::memcpy(got.data() + off, buf.data(), n);
                }
                CHECK(ok);
                CHECK(got == whole);
            }
        }
        std::uint8_t b[8];
        CHECK(!app::scale_pool_range(pool.data(), size, tab, targets[0], size - 4, 8, b));   // a poolon túl
        CHECK(app::scale_pool_range(pool.data(), size, tab, targets[0], size - 8, 8, b));
    }
}

TEST(aux_assignments_roundtrip) {
    std::vector<app::AuxDevice> d = {{0xA00086001234ULL, 7, {{vt::AUX_MASTER, 1, 2}, {vt::AUX_CRANK, 5, 2}}},
                                     {0x1122334455667788ULL, 0, {}}};
    const auto b = app::aux_serialize(d);
    std::vector<app::AuxDevice> r;
    CHECK(app::aux_deserialize(b.data(), b.size(), r));
    CHECK(r.size() == 2 && r[0].name == d[0].name && r[0].model == 7 && r[0].list.size() == 2 &&
          r[0].list[1].function == vt::AUX_CRANK && r[0].list[1].input == 5 && r[1].list.empty());
    auto bad = b;
    bad.pop_back();
    CHECK(!app::aux_deserialize(bad.data(), bad.size(), r));
    CHECK(!app::aux_deserialize(nullptr, 0, r));

    // tárolás: eszközönként, a legutóbbi elöl, legfeljebb 4 eszköz
    std::vector<std::uint8_t> nvs;
    unsigned saves = 0;
    app::AuxN aux([](std::uint16_t, std::uint8_t) {});
    aux.set_storage([&nvs] { return nvs; }, [&nvs, &saves](const std::vector<std::uint8_t> &v) {
        nvs = v;
        ++saves;
        return true;
    });
    CHECK(aux.load(1, 0).empty());
    for (std::uint64_t n = 1; n <= 6; ++n) aux.store(n, 0, {{vt::AUX_LAMP1, static_cast<std::uint16_t>(n), 2}});
    CHECK(saves == 6);
    app::AuxN aux2([](std::uint16_t, std::uint8_t) {});
    aux2.set_storage([&nvs] { return nvs; }, nullptr);
    CHECK(aux2.load(6, 0).size() == 1 && aux2.load(6, 0)[0].input == 6);
    CHECK(aux2.load(3, 0).size() == 1);
    CHECK(aux2.load(2, 0).empty());          // kiesett (csak 4 eszköz)
    CHECK(aux2.load(6, 1).empty());          // más modellkód
    // régi poolból maradt, ismeretlen funkció nem töltődik vissza
    aux.store(9, 0, {{123, 1, 2}, {vt::AUX_ACK, 2, 2}});
    CHECK(aux.load(9, 0).size() == 1);
}

TEST(aux_labels_for_joystick) {
    // a joystick címke üzenetei (protocol/aux_label_protocol.h)
    app::AuxN aux([](std::uint16_t, std::uint8_t) {});
    aux.set_storage([] { return std::vector<std::uint8_t>(); }, [](const std::vector<std::uint8_t> &) { return true; });
    const std::uint64_t joy = 0xA00081000001ULL, other = 0xA00081000002ULL;
    std::vector<std::vector<std::uint8_t>> sent;
    // a VT kliens AKTÍV hozzárendelései (eszközönként)
    std::vector<app::AuxDevice> act;
    auto setdev = [&](std::uint64_t name, std::vector<app::AuxAssignment> list) {
        for (auto &d : act)
            if (d.name == name) {
                d.list = list;
                return;
            }
        app::AuxDevice d;
        d.name = name;
        d.model = 1;
        d.list = list;
        act.push_back(d);
    };
    std::uint8_t master = AUXL_STATE_OFF;
    auto resolve = [&](std::uint64_t n) -> std::uint8_t { return n == joy ? 0x91 : 0xFE; };
    auto state = [&](std::uint16_t fn) -> std::uint8_t { return fn == vt::AUX_MASTER ? master : AUXL_STATE_NONE; };
    auto send = [&](const std::uint8_t *f) {
        sent.emplace_back(f, f + AUXL_FRAME_LEN);
        return true;
    };
    auto tick = [&](std::uint32_t t, int n = 8) {
        for (int i = 0; i < n; ++i) aux.label_tick(t, act, resolve, state, send);
    };
    auto find = [&](std::uint16_t input) -> const std::vector<std::uint8_t> * {
        for (auto it = sent.rbegin(); it != sent.rend(); ++it) {
            auxl_label_t l{};
            if (auxl_decode(it->data(), it->size(), &l) && l.input_obj == input) return &*it;
        }
        return nullptr;
    };
    // nincs hozzárendelés: nem megy semmi
    tick(0);
    CHECK(sent.empty());
    // hozzárendelés: azonnal mindkét sor, a címmel, katalógussal, jelzőkkel
    setdev(joy, {{vt::AUX_MASTER, 200, 2}, {vt::AUX_CRANK, 201, 2}});
    setdev(other, {{vt::AUX_LAMP1, 200, 2}});   // nincs a buszon: nem küldjük
    tick(10);
    auxl_label_t l{};
    CHECK(find(200) && auxl_decode(find(200)->data(), 8, &l));
    CHECK(l.msg == AUXL_MSG_LABEL && l.input_addr == 0x91 && l.catalog == AUXL_CAT_MASTER);
    CHECK((l.flags & AUXL_FLAG_TOGGLE) && l.state == AUXL_STATE_OFF);
    CHECK(find(201) && auxl_decode(find(201)->data(), 8, &l));
    CHECK(l.catalog == AUXL_CAT_CRANK && (l.flags & AUXL_FLAG_HOLD) && l.state == AUXL_STATE_NONE);
    for (const auto &f : sent) CHECK(f[1] == 0x91);
    // állapotváltás: azonnal, a lassú kör előtt
    sent.clear();
    master = AUXL_STATE_ON;
    tick(20, 1);
    CHECK(find(200) && auxl_decode(find(200)->data(), 8, &l) && l.state == AUXL_STATE_ON);
    CHECK(!find(201));
    // lassú kör: AUXL_REFRESH_MS után minden sor újra
    sent.clear();
    tick(20 + AUXL_REFRESH_MS, 4);
    CHECK(find(200) && find(201));
    // a MASTER lekerül a 200-asról: törlés megy ki, a 201 marad
    sent.clear();
    setdev(joy, {{vt::AUX_CRANK, 201, 2}});
    tick(30 + AUXL_REFRESH_MS, 4);
    CHECK(find(200) && auxl_decode(find(200)->data(), 8, &l) && l.msg == AUXL_MSG_CLEAR);
    // a küldés sikertelen: nem akad el, a következő körben újra
    sent.clear();
    aux.label_tick(40 + 2 * AUXL_REFRESH_MS, act, resolve, state, [](const std::uint8_t *) { return false; });
    tick(40 + 4 * AUXL_REFRESH_MS, 4);
    CHECK(find(201));
    // elavult sor nem megy ki: a sorban álló régi címke helyett csak az új hozzárendelés
    sent.clear();
    setdev(joy, {{vt::AUX_LAMP1, 202, 2}, {vt::AUX_CRANK, 201, 2}});
    tick(50 + 6 * AUXL_REFRESH_MS, 1);                     // lassú kör sorba áll (202 = LAMP1)
    setdev(joy, {{vt::AUX_LAMP2, 202, 2}, {vt::AUX_CRANK, 201, 2}});   // átállítás, mielőtt kiment
    tick(60 + 6 * AUXL_REFRESH_MS, 8);
    for (const auto &f : sent) {
        auxl_label_t x{};
        CHECK(auxl_decode(f.data(), 8, &x));
        CHECK(!(x.input_obj == 202 && x.catalog == AUXL_CAT_LAMP1 && &f == &sent.back()));
    }
    CHECK(find(202) && auxl_decode(find(202)->data(), 8, &l) && l.catalog == AUXL_CAT_LAMP2);
    // egy bemeneten két funkciónk: csak a legutóbb hozzárendelt megy (nem villog felváltva)
    sent.clear();
    setdev(joy, {{vt::AUX_LAMP2, 202, 2}, {vt::AUX_ACK, 202, 2}, {vt::AUX_CRANK, 201, 2}});
    tick(65 + 7 * AUXL_REFRESH_MS, 8);
    for (const auto &f : sent) {
        auxl_label_t x{};
        CHECK(auxl_decode(f.data(), 8, &x));
        if (x.input_obj == 202) CHECK(x.catalog == AUXL_CAT_ACK);
    }
    // a joystick (újra)megjelenik a buszon: azonnal megkapja, nem kell a lassú körre várni
    bool online = false;
    auto resolve2 = [&](std::uint64_t n) -> std::uint8_t { return online && n == joy ? 0x92 : 0xFE; };
    tick(70 + 8 * AUXL_REFRESH_MS, 1);
    sent.clear();
    aux.label_tick(80 + 8 * AUXL_REFRESH_MS, act, resolve2, state, send);   // eltűnt
    online = true;
    aux.label_tick(90 + 8 * AUXL_REFRESH_MS, act, resolve2, state, send);   // megjelent, új címen
    CHECK(!sent.empty() && sent.back()[1] == 0x92);
    // a tárolt (preferált) lista NEM számít: a terminálon másik géphez rendelt gombról törlés megy ki,
    // akkor is, ha a preferált listában még ott a régi sor (ez okozta a két gép közti villogást)
    sent.clear();
    aux.store(joy, 1, {{vt::AUX_MASTER, 205, 2}});          // tárolt: B6 = Vetés be/ki
    setdev(joy, {{vt::AUX_MASTER, 205, 2}});
    tick(100 + 9 * AUXL_REFRESH_MS, 4);
    CHECK(find(205) && auxl_decode(find(205)->data(), 8, &l) && l.catalog == AUXL_CAT_MASTER);
    setdev(joy, {});                                          // a terminál elvette (más gépé lett), a tárolt marad
    sent.clear();
    tick(110 + 9 * AUXL_REFRESH_MS, 1);
    CHECK(find(205) && auxl_decode(find(205)->data(), 8, &l) && l.msg == AUXL_MSG_CLEAR);
    sent.clear();
    tick(120 + 11 * AUXL_REFRESH_MS, 8);                      // a lassú kör sem küldi vissza
    CHECK(!find(205));
    // a katalógus: minden pool funkciónak van száma
    for (const auto &f : vt::AUX_FUNCTIONS) CHECK(app::AuxN::label_catalog(f.id, nullptr) != AUXL_CAT_NONE);
    CHECK(auxl_is_label_id(0x18FFA591u) && !auxl_is_label_id(0x18EF2691u));
    CHECK(aux.json().find("\"labels_sent\"") != std::string::npos);
}

TEST(aux_buttons_drive_functions) {
    app::Shared shared;
    {
        Settings st = default_settings();
        st.drive_type = 1;   // elektromos
        st.speed_src = 3;
        st.lights_enable = true;
        st.sim_speed = 0.0f;   // leforgatás csak álló gépnél
        normalize(st);
        shared.core.load(st, Persistent{});
    }
    app::SeederApp a(shared);
    run_app(a, 0.3f);
    auto master = [&] {
        run_app(a, 0.1f);
        std::lock_guard<std::mutex> g(shared.lock);
        return shared.core.status().master;
    };
    auto lamp = [&] {
        run_app(a, 0.1f);
        std::lock_guard<std::mutex> g(shared.lock);
        return shared.core.status().lamp[0];
    };
    auto hold = [&] {
        run_app(a, 0.1f);
        std::lock_guard<std::mutex> g(shared.lock);
        return shared.core.status().crank.hold;
    };
    CHECK(!master());
    // lenyomás → egyszer vált; a nyomva tartás (ismétlődő 2-es) és az elengedés nem
    CHECK(a.aux_input(vt::AUX_MASTER, 1));
    CHECK(master());
    a.aux_input(vt::AUX_MASTER, 2);
    a.aux_input(vt::AUX_MASTER, 2);
    a.aux_input(vt::AUX_MASTER, 0);
    a.aux_input(vt::AUX_MASTER, 0);
    CHECK(master());
    a.aux_input(vt::AUX_MASTER, 1);
    CHECK(!master());
    // ismeretlen funkció
    CHECK(!a.aux_input(1234, 1));
    // munkalámpa a virtuális terminál „aux” eseményével (Windows-program próbája)
    CHECK(!lamp());
    CHECK(a.virtual_vt_event("aux", vt::AUX_LAMP1, 0, 1));
    CHECK(lamp());
    a.virtual_vt_event("aux", vt::AUX_LAMP1, 0, 0);
    CHECK(lamp());
    // leforgatás: nyomva tartásra fut, elengedésre áll
    a.aux_input(vt::AUX_CRANK, 1);
    CHECK(hold());
    a.aux_input(vt::AUX_CRANK, 2);
    CHECK(hold());
    a.aux_input(vt::AUX_CRANK, 0);
    CHECK(!hold());
    CHECK(has(a.aux_json(), "\"functions\":13"));
}

TEST(virtual_terminal_motor_tune_page) {
    app::Shared shared;
    {
        Settings st = default_settings();
        st.drive_type = 1;
        st.speed_src = 3;
        st.sim_speed = 0.0f;
        st.prefill_auto = 0;
        normalize(st);
        shared.core.load(st, Persistent{});
    }
    app::SeederApp a(shared);
    run_app(a, 0.3f);
    auto key = [&](std::uint16_t k) {
        a.virtual_vt_event("key", k, 0, 0);
        run_app(a, 0.3f);
    };
    key(vt::K_MENU);
    key(vt::K_PG_MOTOR);
    std::uint16_t drive_mask = 0;
    for (const auto &p : vt::PAGES)
        if (std::strcmp(p.id, "motor") == 0) drive_mask = p.mask;
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(drive_mask)));
    CHECK(has(vt_json(a), "\"" + std::to_string(drive_mask) + "\":" + std::to_string(vt::SK_MOTOR)));
    key(vt::K_TUNE_PAGE);   // előbb a tudnivalók
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_TUNE_INFO)));
    CHECK(has(vt_json(a), "kb. "));
    key(vt::K_TUNE_GO);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_TUNE)));
    key(vt::K_TUNE_START);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().tune_phase == TunePhase::StartUp);
    }
    run_app(a, 2.0f);
    CHECK(has(vt_json(a), "\"" + std::to_string(vt::OP_TUNE_STATE) + "\":" + std::to_string(vt::STR_TUNE[1])));
    // a lapról kilépve a mérés leáll
    key(vt::K_BACK);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(drive_mask)));
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().tune_phase == TunePhase::Failed);
        CHECK(shared.core.outputs().motor_pwm_pct[0] < 30.0f);
    }
}

TEST(virtual_terminal_jam_test_page) {
    app::Shared shared;
    {
        Settings st = default_settings();
        st.drive_type = 1;
        st.motor_driver = 2;
        st.speed_src = 3;
        st.sim_speed = 0.0f;
        st.prefill_auto = 0;
        normalize(st);
        shared.core.load(st, Persistent{});
    }
    app::SeederApp a(shared);
    run_app(a, 0.3f);
    auto key = [&](std::uint16_t k) {
        a.virtual_vt_event("key", k, 0, 0);
        run_app(a, 0.3f);
    };
    key(vt::K_MENU);
    key(vt::K_GR_DRIVE);   // csoport almenü: Hajtás, motor
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_GR_DRIVE)));
    key(vt::K_PG_JAM);
    std::uint16_t jam_mask = 0;
    for (const auto &p : vt::PAGES)
        if (std::strcmp(p.id, "jam") == 0) jam_mask = p.mask;
    CHECK(has(vt_json(a), "\"" + std::to_string(jam_mask) + "\":" + std::to_string(vt::SK_JAMPG)));
    key(vt::K_JAM_PAGE);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_JAM)));
    CHECK(has(vt_json(a), "\"" + std::to_string(vt::OP_JAM_DRV) + "\":" + std::to_string(vt::STR_DRV[2])));
    key(vt::K_JAM_START);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().jam[0].phase >= JamPhase::TestFwd);
    }
    key(vt::K_BACK);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(jam_mask)));
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().jam[0].phase == JamPhase::Normal);
    }
}

TEST(virtual_terminal_settings_groups) {
    app::Shared shared;
    app::SeederApp a(shared);
    run_app(a, 0.3f);
    auto key = [&](std::uint16_t k) {
        a.virtual_vt_event("key", k, 0, 0);
        run_app(a, 0.3f);
    };
    auto btn = [&](std::uint16_t b) {
        a.virtual_vt_event("button", b, 0, 0);
        run_app(a, 0.3f);
    };
    auto mask_is = [&](std::uint16_t m) { return has(vt_json(a), "\"mask\":" + std::to_string(m)); };
    key(vt::K_MENU);
    CHECK(mask_is(vt::DM_MENU));
    // egyoldalas csoport: közvetlenül az oldal, vissza a menübe
    key(vt::K_GR_RATE);
    CHECK(mask_is(vt::PAGES[vt::GROUPS[0].first_page].mask));
    key(vt::K_BACK);
    CHECK(mask_is(vt::DM_MENU));
    // több oldalas csoport érintőgombbal: almenü → oldal → vissza az almenübe → vissza a menübe
    std::uint16_t speed_mask = 0, speed_btn = 0;
    for (const auto &p : vt::PAGES)
        if (std::strcmp(p.id, "speed") == 0) {
            speed_mask = p.mask;
            speed_btn = p.button;
        }
    btn(vt::BTN_GR_MEASURE);
    CHECK(mask_is(vt::DM_GR_MEASURE));
    btn(speed_btn);
    CHECK(mask_is(speed_mask));
    key(vt::K_BACK);
    CHECK(mask_is(vt::DM_GR_MEASURE));
    key(vt::K_BACK);
    CHECK(mask_is(vt::DM_MENU));
    // minden oldal pontosan egy csoportban
    for (const auto &p : vt::PAGES) CHECK(p.group < sizeof(vt::GROUPS) / sizeof(vt::GROUPS[0]));
    // Hajtás csoport: a hajtás típusa szerint látszanak az oldalak
    auto hid = [&](std::uint16_t id) { return has(vt_json(a), "\"" + std::to_string(id) + "\":1"); };
    auto vis = [&](std::uint16_t id) { return has(vt_json(a), "\"" + std::to_string(id) + "\":0"); };
    auto set_drive = [&](int d) {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_param(seeder::P_drive_type, static_cast<float>(d));
    };
    set_drive(0);   // talajhajtás: csak a Hajtás oldal
    btn(vt::BTN_GR_DRIVE);
    CHECK(mask_is(vt::DM_GR_DRIVE));
    CHECK(hid(vt::CONT_PG_MOTOR) && hid(vt::CONT_PG_JAM) && hid(vt::CONT_PG_KEYA));
    set_drive(1);   // PWM: motor + beszorulás, Keya nem
    run_app(a, 0.3f);
    CHECK(vis(vt::CONT_PG_MOTOR) && vis(vt::CONT_PG_JAM) && hid(vt::CONT_PG_KEYA));
    set_drive(2);   // Keya: minden
    run_app(a, 0.3f);
    CHECK(vis(vt::CONT_PG_KEYA) && vis(vt::CONT_PG_JAM));
}

TEST(virtual_terminal_wifi_service_button_and_icon) {
    app::Shared shared;
    app::SeederApp a(shared);
    std::vector<bool> radio;
    a.wifi().set_driver([&](bool on) { radio.push_back(on); });
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_param(seeder::P_work_sw, 1);   // NO munkakapcsoló, érintkező nyitva: gép FENT
    }
    run_app(a, 0.3f);
    auto hidden = [&](std::uint16_t id) { return has(vt_json(a), "\"" + std::to_string(id) + "\":1"); };
    const auto str_is = [&](std::uint16_t id, const std::string &v) {
        return has(vt_json(a), "\"" + std::to_string(id) + "\":\"" + v + "\"");
    };
    CHECK(!a.wifi().on() && radio.empty());                 // alapból KI
    CHECK(hidden(vt::CONT_WIFI) && str_is(vt::STR_MENU_WIFI, "WiFi: KI"));
    a.virtual_vt_event("key", vt::K_MENU, 0, 0);
    run_app(a, 0.3f);
    a.virtual_vt_event("button", vt::BTN_WIFI, 0, 0);       // menü → WiFi
    run_app(a, 0.3f);
    CHECK(a.wifi().on() && radio.size() == 1 && radio[0]);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_MENU)));   // a menüben marad
    CHECK(str_is(vt::STR_MENU_WIFI, "WiFi: BE 20p"));
    CHECK(!hidden(vt::CONT_WIFI) && has(vt_json(a), "\"" + std::to_string(vt::OUT_WIFI_MIN) + "\":20"));
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(std::string(shared.core.status().message) == "WiFi szerviz mód BE");
    }
    // a gép leengedése (aktív munkakapcsoló) lekapcsolja, és utána nem kapcsolható be
    app::HwInputs hw;
    hw.work_contact = true;
    for (int k = 0; k < 20; ++k) a.update(0.05f, hw);
    CHECK(!a.wifi().on() && radio.size() == 2 && !radio[1]);
    a.virtual_vt_event("button", vt::BTN_WIFI, 0, 0);
    for (int k = 0; k < 10; ++k) a.update(0.05f, hw);
    CHECK(!a.wifi().on());
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(std::string(shared.core.status().message).find("munkakapcsol") != std::string::npos);
    }
    // munkakapcsoló nélkül a "gép lent" nem tiltja
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_param(seeder::P_work_sw, 0);
    }
    for (int k = 0; k < 10; ++k) a.update(0.05f, hw);
    a.virtual_vt_event("button", vt::BTN_WIFI, 0, 0);
    CHECK(a.wifi().on());
    CHECK(a.wifi().json().find("\"source\":\"VT\"") != std::string::npos);
}

TEST(virtual_terminal_tank_page_and_profile_names) {
    app::Shared shared;
    app::SeederApp a(shared);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_param(seeder::P_tank_fill, 1);   // közös
        shared.core.tank_set(0, 500.0f);
    }
    run_app(a, 0.3f);
    const auto str_is = [&](std::uint16_t id, const std::string &v) {
        return has(vt_json(a), "\"" + std::to_string(id) + "\":\"" + v + "\"");
    };
    CHECK(str_is(vt::STR_TANK_C, "500 kg"));
    a.virtual_vt_event("key", vt::K_MENU, 0, 0);
    run_app(a, 0.3f);
    a.virtual_vt_event("button", vt::BTN_PAGE_TANK, 0, 0);
    run_app(a, 0.3f);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_TANK)));
    a.virtual_vt_event("num", vt::VT_IN_TANK1_ADD_DEF.id, 0, 250);   // tankolás +250 kg
    run_app(a, 0.3f);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(std::fabs(shared.core.status().tank_kg[0] - 750.0f) < 0.01f);
    }
    CHECK(str_is(vt::STR_TANK_C, "750 kg"));
    a.virtual_vt_event("key", vt::K_BACK, 0, 0);
    run_app(a, 0.3f);
    CHECK(has(vt_json(a), "\"mask\":" + std::to_string(vt::DM_MENU)));
    // gépprofil: a VT növénylista a táblázatból íródik
    seeder::chart::Table t;
    std::string err;
    CHECK(seeder::chart::parse_csv("Napraforgó;;Betét;10;2\nNapraforgó;;Betét;50;10\n", t, err));
    {
        std::lock_guard<std::mutex> g(shared.lock);
        seeder::chart::set_table(t);
        shared.core.profile_changed(true);
    }
    run_app(a, 0.5f);
    CHECK(str_is(vt::STR_CROP_0, "Napraforg\u00f3"));
    CHECK(str_is(vt::STR_CROP_1, ""));
    CHECK(str_is(vt::STR_SETUP_DYN, "Betét") || str_is(vt::STR_SETUP_DYN, "Bet\u00e9t"));
    seeder::chart::reset_table();
}

namespace {
/// Keya motor modell: a célfordulatot (ford/s, motor egységben) 0,15 s időállandóval követi, válaszol.
struct FakeKeya {
    int node = 1;
    bool enabled = false;
    float cmd = 0.0f, vel = 0.0f;
    double pos = 0.0;
    std::uint32_t faults = 0;
    bool alive = true;
    std::vector<std::pair<std::uint32_t, std::vector<std::uint8_t>>> out;   // válaszok
    unsigned enables = 0, vel_cmds = 0, hb = 0, params = 0;
    float last_cmd_sent = 0.0f;
    void rx(std::uint32_t id, const std::uint8_t *d, std::uint8_t len) {
        if (!alive || static_cast<int>(id >> 6) != node) return;
        const std::uint8_t c = id & 0x3F;
        auto reply_f = [&](float f) {
            std::vector<std::uint8_t> v(4);
            std::memcpy(v.data(), &f, 4);
            out.push_back({id, v});
        };
        switch (c) {
        case 0x00: enabled = false; out.push_back({id, std::vector<std::uint8_t>(4, 0)}); break;
        case 0x01: enabled = true; ++enables; out.push_back({id, std::vector<std::uint8_t>(4, 0)}); break;
        case 0x03: std::memcpy(&cmd, d, 4); last_cmd_sent = cmd; ++vel_cmds; break;
        case 0x0E: {
            std::vector<std::uint8_t> v(8, 0);
            v[0] = enabled ? 1 : 0;
            std::memcpy(v.data() + 4, &faults, 4);
            out.push_back({id, v});
            break;
        }
        case 0x11: reply_f(vel); break;
        case 0x12: reply_f(static_cast<float>(pos)); break;
        case 0x13: reply_f(1.5f); break;
        case 0x14: reply_f(13.2f); break;
        case 0x17: ++params; out.push_back({id, std::vector<std::uint8_t>(d, d + len)}); break;
        case 0x3F: ++hb; break;
        default: break;
        }
        (void)len;
    }
    void step(float dt) {
        const float target = enabled ? cmd : 0.0f;
        vel += (target - vel) * dt / (0.15f + dt);
        pos += vel * dt;
    }
};

void run_keya(app::SeederApp &a, FakeKeya &k, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds / 0.05f); ++i) {
        k.step(0.05f);
        a.update(0.05f, app::HwInputs{});
        for (auto &r : k.out) a.on_can_frame(r.first, r.second.data(), static_cast<std::uint8_t>(r.second.size()));
        k.out.clear();
    }
}
} // namespace

TEST(keya_motor_follows_target_over_can) {
    app::Shared shared;
    {
        Settings st = default_settings();
        st.drive_type = 2;        // elektromos – Keya CAN-motor
        st.meter_count = 1;
        st.keya_unit = 1;         // motortengely
        st.keya_gear = 49.0f;
        st.motor_max_rpm = 120.0f;
        st.work_sw = 0;           // nincs munkakapcsoló
        st.speed_src = 3;
        st.sim_speed = 8.0f;
        st.prefill_auto = 0;
        normalize(st);
        shared.core.load(st, Persistent{});
    }
    app::SeederApp a(shared);
    FakeKeya k;
    a.set_can_sender([&](std::uint32_t id, const std::uint8_t *d, std::uint8_t len) {
        CHECK(id <= 0x7FF);
        k.rx(id, d, len);
        return true;
    });
    run_keya(a, k, 1.0f);
    CHECK(k.params >= 1);   // szívverés-időkorlát beírva
    CHECK(k.hb >= 3);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_master(true);
    }
    run_keya(a, k, 4.0f);
    float target, rpm;
    {
        std::lock_guard<std::mutex> g(shared.lock);
        target = shared.core.status().meter[0].target_rpm;
        rpm = shared.core.status().meter[0].rpm;
        CHECK(shared.core.outputs().motor_pwm_pct[0] > 1.0f);
        CHECK(!(shared.core.status().alarms_active & (1u << static_cast<int>(AlarmId::Motor1Fault))));
    }
    CHECK(k.enabled && k.enables >= 1);
    CHECK(target > 1.0f);
    CHECK(std::fabs(k.last_cmd_sent - target / 60.0f * 49.0f) < 0.05f);   // ford/s a motortengelyen
    CHECK(std::fabs(rpm - target) < target * 0.1f);                        // a pozícióból mért adagoló-fordulat
    CHECK(has(a.keya_json(), "\"online\":true"));
    // a motor elhallgat → riasztás
    k.alive = false;
    run_keya(a, k, 1.5f);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        CHECK(shared.core.status().alarms_active & (1u << static_cast<int>(AlarmId::Motor1Fault)));
    }
    // vetés KI után letiltja (3 s álló cél)
    k.alive = true;
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_master(false);
    }
    run_keya(a, k, 4.5f);
    CHECK(!k.enabled);
}

TEST(keya_setup_mode_rewrites_node_and_baud) {
    app::Shared shared;
    shared.core.load(default_settings(), Persistent{});   // a beállító mód hajtástípustól független
    app::SeederApp a(shared);
    FakeKeya k;
    k.node = 5;                         // ismeretlen címen, 500 kbit/s-on (gyári)
    int motor_kbps = 500, bus_kbps = 250, saved_node = 0, saved_baud = -1, saves = 0;
    a.set_can_sender([&](std::uint32_t id, const std::uint8_t *d, std::uint8_t len) {
        if (bus_kbps != motor_kbps) return true;   // eltérő sebesség: a motor nem hallja
        if (static_cast<int>(id >> 6) == k.node) {
            if ((id & 0x3F) == 0x17 && len == 8) {
                std::int32_t idx, val;
                std::memcpy(&idx, d, 4);
                std::memcpy(&val, d + 4, 4);
                if (idx == 31) saved_node = val;
                if (idx == 32) saved_baud = val;
            }
            if ((id & 0x3F) == 0x19) ++saves;
        }
        k.rx(id, d, len);
        return true;
    });
    a.keya().set_rebaud([&](int kbps) { bus_kbps = kbps; k.out.clear(); return true; });
    std::string err;
    CHECK(!a.keya().start_setup(0, 300, 1, err));          // érvénytelen sebesség
    CHECK(a.keya().start_setup(0, 500, 2, err));           // keresés, új cím: 2
    CHECK(a.keya().setup_busy());
    run_keya(a, k, 3.0f);
    CHECK(saved_node == 2 && saved_baud == 0 && saves == 1);
    CHECK(!k.enabled);
    CHECK(bus_kbps == 250);                                 // visszaállt az ISOBUS sebességre
    CHECK(a.keya().setup_busy());                           // vár a táp ki-be kapcsolására
    CHECK(has(a.keya().setup_json(), "ki-be"));
    // "táp ki-be": a motor az új címen, 250 kbit/s-on jelentkezik
    k.node = saved_node;
    motor_kbps = 250;
    run_keya(a, k, 1.0f);
    CHECK(!a.keya().setup_busy());
    CHECK(has(a.keya().setup_json(), "\"ok\":true"));
    // nem válaszoló motor → hiba, visszaáll 250-re
    k.alive = false;
    CHECK(a.keya().start_setup(3, 500, 1, err));
    run_keya(a, k, 4.0f);
    CHECK(!a.keya().setup_busy() && bus_kbps == 250);
    CHECK(has(a.keya().setup_json(), "\"ok\":false"));
}

TEST(keya_ignores_other_frames) {
    app::KeyaBus kb;
    std::uint8_t d[4] = {0, 0, 0x80, 0x3F};
    CHECK(!kb.on_frame(0x18FEF100u, d, 4));     // 29 bites ISOBUS
    CHECK(!kb.on_frame((5u << 6) | 0x11, d, 4)); // ismeretlen node
    CHECK(kb.on_frame((1u << 6) | 0x11, d, 4));
}

// ------------------------------------------------------------------ WiFi szerviz mód
TEST(wifi_service_rules) {
    app::WifiService w;
    std::vector<bool> drv;
    w.set_driver([&](bool on) { drv.push_back(on); });
    CHECK(!w.on() && w.state() == app::WifiService::Off && w.minutes_left() == 0);   // alapból KI
    // aktív munkakapcsolónál nem kapcsolható be
    w.tick(0.05f, true, 0, false, 20);
    CHECK(w.request(true, app::WifiService::Source::Vt) == app::WifiService::Result::InhibitedWork);
    CHECK(!w.on() && drv.empty());
    w.tick(0.05f, false, 0, false, 20);
    CHECK(w.request(true, app::WifiService::Source::Display) == app::WifiService::Result::Ok);
    CHECK(w.on() && drv.size() == 1 && drv[0]);
    CHECK(w.minutes_left() == 20 && w.state() == app::WifiService::On);
    // tétlenség: 20 perc után lekapcsol
    for (int i = 0; i < 19 * 60; ++i) w.tick(1.0f, false, 0, false, 20);
    CHECK(w.on() && w.minutes_left() == 1);
    // kliens csatlakozik: nem fogy, és a távozásától újra a teljes idő
    for (int i = 0; i < 120; ++i) w.tick(1.0f, false, 1, false, 20);
    CHECK(w.on() && w.state() == app::WifiService::Client);
    w.tick(1.0f, false, 0, false, 20);
    CHECK(w.minutes_left() == 20);
    for (int i = 0; i < 20 * 60 + 2; ++i) w.tick(1.0f, false, 0, false, 20);
    CHECK(!w.on() && drv.size() == 2 && !drv[1]);
    CHECK(w.json().find("tétlenség") != std::string::npos);
    // a munkakapcsoló aktiválódása azonnal lekapcsol – OTA alatt nem, és OTA alatt kézzel sem kapcsolható ki
    w.request(true, app::WifiService::Source::Web);
    w.tick(0.05f, false, 0, true, 20);
    CHECK(w.state() == app::WifiService::Ota);
    w.tick(0.05f, true, 0, true, 20);
    CHECK(w.on());
    CHECK(w.request(false, app::WifiService::Source::Vt) == app::WifiService::Result::BusyOta && w.on());
    for (int i = 0; i < 61 * 60; ++i) w.tick(1.0f, false, 0, true, 5);   // OTA alatt az időkorlát sem jár le
    CHECK(w.on());
    w.tick(0.05f, true, 0, false, 5);
    CHECK(!w.on());
    // az időkorlát 5–60 perc közé szorul
    w.tick(0.05f, false, 0, false, 5);
    CHECK(w.request(true, app::WifiService::Source::Input) == app::WifiService::Result::Ok);
    w.tick(0.05f, false, 0, false, 1);
    CHECK(w.minutes_left() == 5);
    w.tick(0.05f, false, 0, false, 500);
    CHECK(w.minutes_left() == 60);
    CHECK(w.toggle(app::WifiService::Source::Vt) == app::WifiService::Result::Ok && !w.on());
}

// ------------------------------------------------------------------ külső kijelző (protokoll logika)
namespace {
struct FakeDisplay {
    std::vector<std::array<std::uint8_t, 8>> tx;
    app::ExtDisplay d;
    int light_calls = 0, wifi_calls = 0;
    app::ExtAck wifi_answer{};
    FakeDisplay() {
        d.set_sender([this](const std::uint8_t *f) {
            std::array<std::uint8_t, 8> a{};
            std::memcpy(a.data(), f, 8);
            tx.push_back(a);
            return true;
        });
        app::ExtDisplay::Handlers h;
        h.light = [this](const extdisp_light_command_t &c) {
            ++light_calls;
            return c.light == 2 ? app::ExtAck{EXTDISP_ACK_INHIBITED, EXTDISP_INHIBIT_NO_SUCH_UNIT} : app::ExtAck{};
        };
        h.wifi = [this](const extdisp_wifi_command_t &) {
            ++wifi_calls;
            return wifi_answer;
        };
        d.set_handlers(h);
    }
    int count(std::uint8_t id) const {
        int n = 0;
        for (const auto &f : tx) n += f[0] == id;
        return n;
    }
    const std::array<std::uint8_t, 8> *last(std::uint8_t id) const {
        for (auto it = tx.rbegin(); it != tx.rend(); ++it)
            if ((*it)[0] == id) return &*it;
        return nullptr;
    }
};
app::ExtDisplayMachine machine() {
    app::ExtDisplayMachine m;
    m.caps.machine_type = EXTDISP_MACHINE_SEEDER;
    m.caps.protocol_version = EXTDISP_PROTOCOL_VERSION;
    m.caps.tank_count = 2;
    m.caps.tank_mode = EXTDISP_TANK_MODE_SHARED;
    m.caps.feeder_count = 2;
    m.caps.light_count = 2;
    m.caps.features = EXTDISP_FEATURE_LIGHTS | EXTDISP_FEATURE_WIFI_SERVICE;
    m.caps.fw_major = 2;
    m.flags = EXTDISP_ST_FLAG_MOVING | EXTDISP_ST_FLAG_LIGHT2;
    m.speed_ckmh = 812;
    return m;
}
void hb(app::ExtDisplay &d, std::uint8_t counter, std::uint8_t flags) {
    extdisp_heartbeat_t h{counter, flags, EXTDISP_SCREEN_MAIN};
    std::uint8_t f[8];
    extdisp_encode_heartbeat(&h, f);
    d.on_frame(f, 8);
}
} // namespace

TEST(ext_display_capabilities_and_status) {
    FakeDisplay fd;
    auto m = machine();
    fd.d.tick(1000, false, m);   // nincs kijelző a buszon: semmit nem küld
    CHECK(fd.tx.empty());
    fd.d.tick(1020, true, m);    // megjelent: képességek + gépállapot azonnal
    CHECK(fd.count(EXTDISP_ID_CAPABILITIES) == 1 && fd.count(EXTDISP_ID_MACHINE_STATUS) == 1);
    extdisp_capabilities_t c{};
    CHECK(extdisp_decode_capabilities(fd.last(EXTDISP_ID_CAPABILITIES)->data(), 8, &c) == EXTDISP_OK);
    CHECK(c.machine_type == EXTDISP_MACHINE_SEEDER && c.protocol_version == 1 && c.feeder_count == 2 &&
          c.tank_count == 2 && c.light_count == 2 && c.fw_major == 2);
    CHECK((c.features & EXTDISP_FEATURE_MACHINE_CALIB) == 0);   // a leforgatás gomb rejtve (2. kör)
    CHECK((*fd.last(EXTDISP_ID_CAPABILITIES))[4] == 0x20);       // adagolók a bit4–5-ben, közös tartály
    extdisp_machine_status_t st{};
    CHECK(extdisp_decode_machine_status(fd.last(EXTDISP_ID_MACHINE_STATUS)->data(), 8, &st) == EXTDISP_OK);
    CHECK(st.counter == 0 && st.speed_ckmh == 812 && st.flags == (EXTDISP_ST_FLAG_MOVING | EXTDISP_ST_FLAG_LIGHT2));
    CHECK((*fd.last(EXTDISP_ID_MACHINE_STATUS))[5] == 0xFF);    // tartalék bájt
    // 200 ms-onként gépállapot (számláló nő), 5 s-onként képességek
    for (std::uint32_t t = 1040; t <= 6020; t += 20) fd.d.tick(t, true, m);
    CHECK(fd.count(EXTDISP_ID_MACHINE_STATUS) >= 25 && fd.count(EXTDISP_ID_MACHINE_STATUS) <= 27);
    CHECK(fd.count(EXTDISP_ID_CAPABILITIES) == 2);
    CHECK(extdisp_decode_machine_status(fd.last(EXTDISP_ID_MACHINE_STATUS)->data(), 8, &st) == EXTDISP_OK && st.counter >= 24);
    CHECK(fd.count(EXTDISP_ID_WIFI_STATUS) == 0 && fd.count(EXTDISP_ID_TANK_STATUS) == 0);
    // eltűnik, majd újra megjelenik: azonnal újra képességek
    fd.d.tick(6040, false, m);
    fd.d.tick(6060, true, m);
    CHECK(fd.count(EXTDISP_ID_CAPABILITIES) == 3);
    // WiFi állapot 1 s-onként, amíg be van; kikapcsoláskor még egyszer KI
    m.wifi_state = EXTDISP_WIFI_ON;
    m.wifi_minutes = 20;
    for (std::uint32_t t = 6080; t <= 8080; t += 20) fd.d.tick(t, true, m);
    CHECK(fd.count(EXTDISP_ID_WIFI_STATUS) == 3);
    extdisp_wifi_status_t w{};
    CHECK(extdisp_decode_wifi_status(fd.last(EXTDISP_ID_WIFI_STATUS)->data(), 8, &w) == EXTDISP_OK && w.state == 1 && w.minutes_left == 20);
    m.wifi_state = EXTDISP_WIFI_OFF;
    fd.d.tick(8100, true, m);
    fd.d.tick(9500, true, m);
    CHECK(fd.count(EXTDISP_ID_WIFI_STATUS) == 4);
    CHECK(extdisp_decode_wifi_status(fd.last(EXTDISP_ID_WIFI_STATUS)->data(), 8, &w) == EXTDISP_OK && w.state == 0);
    // tartály: csak ha a funkció be van jelentve
    m.tank_n = 1;
    m.tanks[0] = {EXTDISP_TANK_SHARED, 8505, 64};
    fd.d.tick(11000, true, m);
    CHECK(fd.count(EXTDISP_ID_TANK_STATUS) == 0);
    m.caps.features |= EXTDISP_FEATURE_TANK;
    fd.d.tick(12000, true, m);
    extdisp_tank_status_t ts{};
    CHECK(fd.count(EXTDISP_ID_TANK_STATUS) == 1 &&
          extdisp_decode_tank_status(fd.last(EXTDISP_ID_TANK_STATUS)->data(), 8, &ts) == EXTDISP_OK &&
          ts.remaining_hg == 8505 && ts.fill_percent == 64);
}

TEST(ext_display_heartbeat_timeout_and_stop) {
    FakeDisplay fd;
    const auto m = machine();
    fd.d.tick(100, true, m);
    CHECK(!fd.d.connected());
    hb(fd.d, 1, 0);
    fd.d.tick(120, true, m);
    CHECK(fd.d.connected() && !fd.d.stop_held());
    const std::size_t before = fd.tx.size();
    hb(fd.d, 2, EXTDISP_HB_FLAG_STOP);   // STOP: szívverésre nincs nyugta
    fd.d.tick(140, true, m);
    CHECK(fd.d.stop_held() && fd.d.stop_edges() == 1);
    CHECK(fd.count(EXTDISP_ID_ACK) == 0 && fd.tx.size() == before);
    hb(fd.d, 3, EXTDISP_HB_FLAG_STOP);   // nyomva tartva: nem új él
    hb(fd.d, 4, EXTDISP_HB_FLAG_START);
    fd.d.tick(160, true, m);
    CHECK(fd.d.stop_edges() == 1 && !fd.d.stop_held() && fd.d.start_held());
    // 1 s kimaradás: a kapcsolat elveszett, a gombok elengedettnek számítanak
    fd.d.tick(1100, true, m);
    CHECK(fd.d.connected());
    fd.d.tick(1170, true, m);
    CHECK(!fd.d.connected() && !fd.d.start_held());
    hb(fd.d, 5, EXTDISP_HB_FLAG_STOP);
    fd.d.tick(1180, true, m);
    CHECK(fd.d.connected() && fd.d.stop_held() && fd.d.stop_edges() == 2);
    fd.d.tick(1200, false, m);           // a kijelző eltűnt a buszról
    CHECK(!fd.d.connected() && !fd.d.stop_held());
}

TEST(ext_display_commands_and_acks) {
    FakeDisplay fd;
    const auto m = machine();
    fd.d.tick(0, true, m);
    auto ack = [&](std::uint8_t id) {
        extdisp_ack_t a{};
        const auto *f = fd.last(EXTDISP_ID_ACK);
        if (!f || extdisp_decode_ack(f->data(), 8, &a) != EXTDISP_OK || a.command_id != id) a.result = 0xEE;
        return a;
    };
    std::uint8_t f[8];
    // lámpa 1 vált → OK
    extdisp_light_command_t lc{1, EXTDISP_LIGHT_TOGGLE};
    extdisp_encode_light_command(&lc, f);
    fd.d.on_frame(f, 8);
    CHECK(fd.light_calls == 0);   // a fogadó szálon nem hajt végre
    fd.d.tick(20, true, m);
    CHECK(fd.light_calls == 1 && ack(EXTDISP_ID_LIGHT_COMMAND).result == EXTDISP_ACK_OK);
    CHECK((*fd.last(EXTDISP_ID_ACK))[3] == 0 && (*fd.last(EXTDISP_ID_ACK))[4] == 0xFF);
    // lámpa 2: a handler tiltja (nincs ilyen) → tiltva, ok 7
    lc.light = 2;
    extdisp_encode_light_command(&lc, f);
    fd.d.on_frame(f, 8);
    fd.d.tick(40, true, m);
    CHECK(ack(EXTDISP_ID_LIGHT_COMMAND).result == EXTDISP_ACK_INHIBITED && ack(EXTDISP_ID_LIGHT_COMMAND).inhibit_reason == 7);
    // hibás mező (3. lámpa, ERR_VALUE) → hibás adat, a handler nem hívódik
    const std::uint8_t bad_light[8] = {EXTDISP_ID_LIGHT_COMMAND, 3, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    fd.d.on_frame(bad_light, 8);
    fd.d.tick(60, true, m);
    CHECK(fd.light_calls == 2 && ack(EXTDISP_ID_LIGHT_COMMAND).result == EXTDISP_ACK_BAD_DATA);
    // rövid keret → hibás adat
    fd.d.on_frame(bad_light, 5);
    fd.d.tick(80, true, m);
    CHECK(ack(EXTDISP_ID_LIGHT_COMMAND).result == EXTDISP_ACK_BAD_DATA);
    // WiFi: a handler válasza megy vissza (tiltva: munkakapcsoló)
    fd.wifi_answer = {EXTDISP_ACK_INHIBITED, EXTDISP_INHIBIT_WORK_SWITCH};
    extdisp_wifi_command_t wc{EXTDISP_WIFI_CMD_ON};
    extdisp_encode_wifi_command(&wc, f);
    fd.d.on_frame(f, 8);
    fd.d.tick(100, true, m);
    CHECK(fd.wifi_calls == 1 && ack(EXTDISP_ID_WIFI_COMMAND).result == EXTDISP_ACK_INHIBITED &&
          ack(EXTDISP_ID_WIFI_COMMAND).inhibit_reason == EXTDISP_INHIBIT_WORK_SWITCH);
    const std::uint8_t bad_wifi[8] = {EXTDISP_ID_WIFI_COMMAND, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    fd.d.on_frame(bad_wifi, 8);
    fd.d.tick(120, true, m);
    CHECK(fd.wifi_calls == 1 && ack(EXTDISP_ID_WIFI_COMMAND).result == EXTDISP_ACK_BAD_DATA);
    // leforgatás (0x10): handler nélkül tiltva, ok 8; a régi 0x11 (megszűnt) ismeretlen parancs → ok 8
    extdisp_calib_command_t cc{EXTDISP_CALIB_ACT_NEW, 0, 0};
    extdisp_encode_calib_command(&cc, f);
    fd.d.on_frame(f, 8);
    fd.d.tick(140, true, m);
    CHECK(ack(EXTDISP_ID_CALIB_COMMAND).result == EXTDISP_ACK_INHIBITED && ack(EXTDISP_ID_CALIB_COMMAND).inhibit_reason == 8);
    const std::uint8_t old_weight[8] = {0x11, 1, 0xD2, 0x04, 0, 0, 0xFF, 0xFF};
    fd.d.on_frame(old_weight, 8);
    fd.d.tick(160, true, m);
    CHECK(ack(0x11).result == EXTDISP_ACK_INHIBITED && ack(0x11).inhibit_reason == 8);
    // tartály: nincs handler → tiltva, ok 8; ismeretlen parancs → tiltva, ok 8
    extdisp_tank_command_t tc{0, EXTDISP_TANK_ACT_ADD, 2500};
    extdisp_encode_tank_command(&tc, f);
    fd.d.on_frame(f, 8);
    const std::uint8_t unknown[8] = {0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    fd.d.on_frame(unknown, 8);
    fd.d.tick(180, true, m);
    CHECK(fd.count(EXTDISP_ID_ACK) == 10);
    CHECK(ack(0x05).result == EXTDISP_ACK_INHIBITED && ack(0x05).inhibit_reason == 8);
    // állapot-azonosító a kijelzőtől: nem parancs, nincs nyugta
    const std::uint8_t status_id[8] = {EXTDISP_ID_MACHINE_STATUS, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF};
    fd.d.on_frame(status_id, 8);
    fd.d.tick(200, true, m);
    CHECK(fd.count(EXTDISP_ID_ACK) == 10);
    CHECK(fd.d.json().find("\"acks\":10") != std::string::npos);
    // kapcsolat nélkül a sorban álló parancs elvész (nincs kinek nyugtázni)
    extdisp_encode_light_command(&lc, f);
    fd.d.on_frame(f, 8);
    fd.d.tick(220, false, m);
    fd.d.tick(240, true, m);
    CHECK(fd.count(EXTDISP_ID_ACK) == 10);
}

// --------------------------------------------------------------------------- külső kijelző: leforgatás, turbina
namespace {
void hb_screen(app::ExtDisplay &d, std::uint8_t counter, std::uint8_t flags, std::uint8_t screen) {
    extdisp_heartbeat_t h{counter, flags, screen};
    std::uint8_t f[8];
    extdisp_encode_heartbeat(&h, f);
    d.on_frame(f, 8);
}
app::ExtDisplayMachine calib_machine() {
    app::ExtDisplayMachine m = machine();
    m.caps.features |= EXTDISP_FEATURE_MACHINE_CALIB;
    m.calib = {EXTDISP_CALIB_FLAG_SESSION, 1, 0, 1234, 850, 3};
    m.calib_result = {1, 4500, 52941};
    m.weight_count = 3;
    m.weights_g[0] = 1500;
    m.weights_g[1] = 2000;
    m.weights_g[2] = 1000;
    m.saved_n = 2;
    m.saved_mg_per_rev[0] = 235300;
    m.saved_mg_per_rev[1] = 120000;
    return m;
}
} // namespace

TEST(ext_display_calib_status_only_on_calib_screen) {
    FakeDisplay fd;
    auto m = calib_machine();
    fd.d.tick(0, true, m);
    hb_screen(fd.d, 1, 0, EXTDISP_SCREEN_MAIN);
    for (std::uint32_t t = 20; t <= 1000; t += 20) fd.d.tick(t, true, m);
    CHECK(fd.count(EXTDISP_ID_CALIB_STATUS) == 0 && fd.count(EXTDISP_ID_CALIB_SAVED) == 0);   // főképernyő: semmi
    // a leforgatás képernyőn: 0x90 / 0x91 / 0x93 200 ms-onként, 0x94 másodpercenként mindkét adagolóra
    fd.tx.clear();
    std::uint32_t t = 1000;
    for (int k = 0; k < 50; ++k) {   // 1 s
        t += 20;
        if (k % 10 == 0) hb_screen(fd.d, static_cast<std::uint8_t>(k), 0, EXTDISP_SCREEN_CALIB);
        fd.d.tick(t, true, m);
    }
    CHECK(fd.count(EXTDISP_ID_CALIB_STATUS) >= 5 && fd.count(EXTDISP_ID_CALIB_STATUS) <= 6);
    CHECK(fd.count(EXTDISP_ID_CALIB_RESULT) == fd.count(EXTDISP_ID_CALIB_STATUS));
    CHECK(fd.count(EXTDISP_ID_CALIB_WEIGHT_ITEM) == fd.count(EXTDISP_ID_CALIB_STATUS));
    CHECK(fd.count(EXTDISP_ID_SCALE_STATUS) == 0);                         // nincs mérleg
    CHECK(fd.count(EXTDISP_ID_CALIB_SAVED) >= 2 && fd.count(EXTDISP_ID_CALIB_SAVED) <= 4);
    extdisp_calib_status_t cs{};
    CHECK(extdisp_decode_calib_status(fd.last(EXTDISP_ID_CALIB_STATUS)->data(), 8, &cs) == EXTDISP_OK);
    CHECK(cs.counted_centirev == 1234 && cs.target_decirev == 850 && cs.weight_count == 3 && cs.feeder == 1);
    extdisp_calib_result_t cr{};
    CHECK(extdisp_decode_calib_result(fd.last(EXTDISP_ID_CALIB_RESULT)->data(), 8, &cr) == EXTDISP_OK);
    CHECK(cr.total_g == 4500 && cr.mg_per_rev == 52941);
    // a tételek körbejárnak: 0, 1, 2, 0, …
    std::vector<int> idx;
    std::uint32_t sum = 0;
    for (const auto &f : fd.tx)
        if (f[0] == EXTDISP_ID_CALIB_WEIGHT_ITEM) {
            extdisp_calib_weight_item_t w{};
            CHECK(extdisp_decode_calib_weight_item(f.data(), 8, &w) == EXTDISP_OK);
            CHECK(w.count == 3);
            if (idx.size() < 3) sum += w.weight_g;
            idx.push_back(w.index);
        }
    CHECK(idx.size() >= 3 && idx[0] == 0 && idx[1] == 1 && idx[2] == 2 && sum == 4500);
    // mentett értékek: 1. és 2. adagoló
    bool f1 = false, f2 = false;
    for (const auto &f : fd.tx)
        if (f[0] == EXTDISP_ID_CALIB_SAVED) {
            extdisp_calib_saved_t sv{};
            CHECK(extdisp_decode_calib_saved(f.data(), 8, &sv) == EXTDISP_OK);
            f1 |= sv.feeder == 1 && sv.mg_per_rev == 235300;
            f2 |= sv.feeder == 2 && sv.mg_per_rev == 120000;
        }
    CHECK(f1 && f2);
    // mérleggel a 0x92 is megy
    m.scale = true;
    m.scale_status = {EXTDISP_SCALE_FLAG_VALID | EXTDISP_SCALE_FLAG_STABLE, -125};
    fd.tx.clear();
    hb_screen(fd.d, 60, 0, EXTDISP_SCREEN_CALIB);
    fd.d.tick(t + 220, true, m);
    extdisp_scale_status_t ss{};
    CHECK(fd.last(EXTDISP_ID_SCALE_STATUS) &&
          extdisp_decode_scale_status(fd.last(EXTDISP_ID_SCALE_STATUS)->data(), 8, &ss) == EXTDISP_OK &&
          ss.weight_dg == -125 && ss.flags == 3);
    // üres lista: egy 0 darabos tétel
    m.weight_count = 0;
    fd.tx.clear();
    hb_screen(fd.d, 61, 0, EXTDISP_SCREEN_CALIB);
    fd.d.tick(t + 440, true, m);
    extdisp_calib_weight_item_t w0{};
    CHECK(fd.last(EXTDISP_ID_CALIB_WEIGHT_ITEM) &&
          extdisp_decode_calib_weight_item(fd.last(EXTDISP_ID_CALIB_WEIGHT_ITEM)->data(), 8, &w0) == EXTDISP_OK &&
          w0.count == 0 && w0.weight_g == 0);
    // a funkció nélkül (képesség bit3 = 0) a leforgatás képernyőn sem megy semmi
    m.caps.features &= static_cast<std::uint8_t>(~EXTDISP_FEATURE_MACHINE_CALIB);
    fd.tx.clear();
    hb_screen(fd.d, 62, 0, EXTDISP_SCREEN_CALIB);
    fd.d.tick(t + 660, true, m);
    CHECK(fd.count(EXTDISP_ID_CALIB_STATUS) == 0);
    // a gépállapotban a turbina fordulat
    m.fan_rpm = 3520;
    fd.d.tick(t + 880, true, m);
    extdisp_machine_status_t ms{};
    CHECK(extdisp_decode_machine_status(fd.last(EXTDISP_ID_MACHINE_STATUS)->data(), 8, &ms) == EXTDISP_OK && ms.fan_rpm == 3520);
}

TEST(ext_display_calib_hold_rules) {
    FakeDisplay fd;
    const auto m = calib_machine();
    fd.d.tick(1000, true, m);
    hb_screen(fd.d, 1, EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_CALIB);
    CHECK(fd.d.calib_hold(1010));
    CHECK(fd.d.calib_hold(1599));
    CHECK(!fd.d.calib_hold(1600));                                   // 600 ms kimaradás
    fd.d.tick(1200, true, m);
    hb_screen(fd.d, 2, EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_MAIN);  // más képernyőn a START semmit nem tesz
    CHECK(!fd.d.calib_hold(1210));
    hb_screen(fd.d, 3, EXTDISP_HB_FLAG_START | EXTDISP_HB_FLAG_STOP, EXTDISP_SCREEN_CALIB);
    CHECK(!fd.d.calib_hold(1210));                                   // STOP: nincs tartás
    hb_screen(fd.d, 4, 0, EXTDISP_SCREEN_CALIB);
    CHECK(!fd.d.calib_hold(1210));                                   // elengedve
}

namespace {
// SeederApp + mag CAN nélkül: a kijelző kereteit közvetlenül adjuk, a nyugtákat elkapjuk
struct CalibRig {
    app::Shared shared;
    std::unique_ptr<app::SeederApp> a;
    std::vector<std::array<std::uint8_t, 8>> tx;
    std::uint32_t t0 = 0;
    explicit CalibRig(const std::function<void(Settings &)> &cfg) {
        Settings st = default_settings();
        st.prefill_auto = 0;
        cfg(st);
        normalize(st);
        shared.core.load(st, Persistent{});
        a = std::make_unique<app::SeederApp>(shared);
        a->ext_display().set_sender([this](const std::uint8_t *f) {
            std::array<std::uint8_t, 8> x{};
            std::memcpy(x.data(), f, 8);
            tx.push_back(x);
            return true;
        });
    }
    std::uint32_t now() const { return isobus::SystemTiming::get_timestamp_ms(); }
    app::ExtDisplayMachine snapshot_machine() {
        app::Snapshot sn;
        {
            std::lock_guard<std::mutex> g(shared.lock);
            sn.st = shared.core.status();
            sn.set = shared.core.settings();
            sn.per = shared.core.persistent();
        }
        return a->ext_display_machine(sn, now());
    }
    // a kijelző-kapcsolat egy ciklusa (a valódi alkalmazásban a do_start után az update hívja)
    void link_tick() { a->ext_display().tick(now(), true, snapshot_machine()); }
    extdisp_ack_t cmd(std::uint8_t action, std::uint8_t param = 0, std::uint32_t value = 0) {
        extdisp_calib_command_t c{action, param, value};
        std::array<std::uint8_t, 8> f{};
        CHECK(extdisp_encode_calib_command(&c, f.data()) == EXTDISP_OK);
        return raw(f);
    }
    extdisp_ack_t raw(const std::array<std::uint8_t, 8> &f) {
        tx.clear();
        a->ext_display().on_frame(f.data(), 8);
        link_tick();
        extdisp_ack_t r{};
        r.result = 0xEE;
        for (const auto &x : tx)
            if (x[0] == EXTDISP_ID_ACK) extdisp_decode_ack(x.data(), 8, &r);
        return r;
    }
    void run(float s, const app::HwInputs &hw = app::HwInputs{}) {
        for (int k = 0; k < static_cast<int>(s / 0.05f + 0.5f); ++k) a->update(0.05f, hw);
    }
    Status st() {
        std::lock_guard<std::mutex> g(shared.lock);
        return shared.core.status();
    }
};
bool inhibited(const extdisp_ack_t &a, std::uint8_t reason) {
    return a.result == EXTDISP_ACK_INHIBITED && a.inhibit_reason == reason;
}
bool ok(const extdisp_ack_t &a) { return a.result == EXTDISP_ACK_OK; }
} // namespace

TEST(ext_display_calib_commands_on_core) {
    // talajhajtás, két adagoló, 1 imp/ford tengelyjeladó (kézi tekerés)
    CalibRig r([](Settings &st) { st.drive_type = 0; st.meter_count = 2; st.meter_ppr = 1; });
    r.link_tick();
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_NEW)));
    CHECK(r.st().crank.session && !r.st().crank.armed);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_FEEDER, 2)) && r.st().crank.meter == 1);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_FEEDER, 1)) && r.st().crank.meter == 0);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_TURNS, 2)) && r.st().crank.turn_option == 2);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_TURNS, 0)) && r.st().crank.turn_option == 0);
    CHECK(r.raw({EXTDISP_ID_CALIB_COMMAND, EXTDISP_CALIB_ACT_SELECT_TURNS, 3, 0, 0, 0, 0, 0xFF}).result ==
          EXTDISP_ACK_BAD_DATA);   // a protokoll szerint érvénytelen
    // mentés tömeg nélkül: ok 11
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_SAVE), EXTDISP_INHIBIT_NO_WEIGHT));
    // részmérések (gramm → kg), a VT / web ugyanezt a listát látja
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 1250)));
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 750)));
    CHECK(r.st().crank.weight_count == 2 && std::fabs(r.st().crank.measured_kg - 2.0f) < 1e-4f);
    CHECK(r.raw({EXTDISP_ID_CALIB_COMMAND, EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 0, 0, 0, 0, 0xFF}).result == EXTDISP_ACK_BAD_DATA);
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_DELETE_WEIGHT, 5), EXTDISP_INHIBIT_BAD_PARAM));   // nincs ilyen tétel
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_DELETE_WEIGHT, 0)) && r.st().crank.weight_count == 1 &&
          std::fabs(r.st().crank.weights[0] - 0.75f) < 1e-4f);
    for (int i = 0; i < 9; ++i) r.cmd(EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 100);
    CHECK(r.st().crank.weight_count == 10);
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 100), EXTDISP_INHIBIT_LIST_FULL));
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_DELETE_WEIGHT, EXTDISP_CALIB_DELETE_ALL)) && r.st().crank.weight_count == 0);
    // mérleg: nincs engedélyezve → nem támogatott (8)
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TAKE_SCALE), EXTDISP_INHIBIT_NOT_SUPPORTED));
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TARE_SCALE), EXTDISP_INHIBIT_NOT_SUPPORTED));
    // tekerés: 1 imp/ford-nál az első impulzus a nullpont, utána számol (85 fordulat)
    app::HwInputs hw;
    hw.meter[0].count = 1;
    r.run(0.05f, hw);
    CHECK(r.st().crank.armed && r.st().crank.counted_revs < 0.01f);
    for (int k = 0; k < 85; ++k) r.run(0.05f, hw);
    CHECK(std::fabs(r.st().crank.counted_revs - 85.0f) < 0.01f && r.st().crank.target_reached);
    // 1,7 kg / 85 fordulat = 20 g/ford, mentés → a beállításokba (VT / web is ezt látja)
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 1700)));
    auto mm = r.snapshot_machine();
    CHECK(mm.calib_result.total_g == 1700 && mm.calib_result.mg_per_rev == 20000);
    CHECK(mm.calib.counted_centirev == 8500 && mm.calib.target_decirev == 850 &&
          (mm.calib.flags & EXTDISP_CALIB_FLAG_TARGET_REACHED) && (mm.calib.flags & EXTDISP_CALIB_FLAG_ZERO_FOUND) &&
          !(mm.calib.flags & EXTDISP_CALIB_FLAG_ELECTRIC));
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SAVE)));
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        CHECK(std::fabs(r.shared.core.settings().cal1_kg_rev - 0.02f) < 1e-5f);
    }
    mm = r.snapshot_machine();
    CHECK(mm.saved_n == 2 && mm.saved_mg_per_rev[0] == 20000);
    // másolás a másik adagolóra
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_COPY_TO_OTHER)));
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        CHECK(std::fabs(r.shared.core.settings().cal2_kg_rev - 0.02f) < 1e-5f);
    }
    // ismeretlen művelet → hibás adat (a dekóder szűri)
    CHECK(r.raw({EXTDISP_ID_CALIB_COMMAND, 10, 0, 0, 0, 0, 0, 0xFF}).result == EXTDISP_ACK_BAD_DATA);
}

TEST(ext_display_calib_single_meter_and_scale) {
    // egy adagoló: a 2. nem választható, a másolás „nincs ilyen egység”; mérleg engedélyezve, adat nélkül: 9
    CalibRig r([](Settings &st) { st.drive_type = 0; st.meter_count = 1; st.scale_enable = 1; });
    r.run(0.1f);
    r.link_tick();
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_SELECT_FEEDER, 2), EXTDISP_INHIBIT_NO_SUCH_UNIT));
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_COPY_TO_OTHER), EXTDISP_INHIBIT_NO_SUCH_UNIT));
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TAKE_SCALE), EXTDISP_INHIBIT_NO_SCALE_DATA));
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TARE_SCALE), EXTDISP_INHIBIT_NO_SCALE_DATA));
    auto mm = r.snapshot_machine();
    CHECK((mm.caps.features & EXTDISP_FEATURE_SCALE) && (mm.caps.features & EXTDISP_FEATURE_MACHINE_CALIB) && mm.scale);
    CHECK(mm.saved_n == 1);
    // mérlegadattal: tára, majd üres mérleg (10), rátétel után átvétel
    app::HwInputs hw;
    hw.scale_valid = true;
    hw.scale_raw = 5000.0f;
    r.run(1.0f, hw);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_TARE_SCALE)));
    r.run(0.5f, hw);
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TAKE_SCALE), EXTDISP_INHIBIT_SCALE_EMPTY));
    float factor;
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        factor = r.shared.core.settings().scale_factor;
    }
    hw.scale_raw = 5000.0f + 2.5f * factor;   // 2,5 kg
    r.run(3.0f, hw);
    mm = r.snapshot_machine();
    for (int k = 0; k < 6; ++k) {   // a stabilitás ~1 s-os mintázás (200 ms-onként)
        r.run(0.2f, hw);
        mm = r.snapshot_machine();
    }
    CHECK((mm.scale_status.flags & EXTDISP_SCALE_FLAG_VALID) && std::abs(mm.scale_status.weight_dg - 25000) <= 5);
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_TAKE_SCALE)) && r.st().crank.weight_count == 1);
    // a panelen nincs mérleg (RCv1.7): a funkció nem jelenik meg, a parancs nem támogatott
    r.a->set_board_has_scale(false);
    mm = r.snapshot_machine();
    CHECK(!(mm.caps.features & EXTDISP_FEATURE_SCALE) && !mm.scale);
    CHECK(inhibited(r.cmd(EXTDISP_CALIB_ACT_TARE_SCALE), EXTDISP_INHIBIT_NOT_SUPPORTED));
}

TEST(ext_display_calib_half_turn_by_hand) {
    // 42,5 fordulat 1 imp/ford jeladóval: a jelző él, a 42 egész után a felet kézzel kell rátenni
    CalibRig r([](Settings &st) { st.drive_type = 0; st.meter_ppr = 1; });
    r.link_tick();
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_TURNS, 1)));
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_NEW)));
    auto mm = r.snapshot_machine();
    CHECK((mm.calib.flags & EXTDISP_CALIB_FLAG_HALF_BY_HAND) && mm.calib.target_decirev == 425 && mm.calib.turn_option == 1);
    CHECK(!(mm.calib.flags & EXTDISP_CALIB_FLAG_ZERO_FOUND));   // nullpontra vár
    app::HwInputs hw;
    hw.meter[0].count = 1;
    for (int k = 0; k < 43; ++k) r.run(0.05f, hw);   // nullpont + 42 fordulat
    mm = r.snapshot_machine();
    CHECK(mm.calib.counted_centirev == 4200 && (mm.calib.flags & EXTDISP_CALIB_FLAG_ZERO_FOUND));
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        CHECK(std::fabs(r.shared.core.crank_effective_revs() - 42.5) < 1e-6);
    }
    // enkóderrel (sok impulzus) nincs ilyen jelzés, és nullpont sem kell
    CalibRig e([](Settings &st) { st.drive_type = 1; st.encoder_ppr = 50; });
    e.link_tick();
    e.cmd(EXTDISP_CALIB_ACT_SELECT_TURNS, 1);
    e.cmd(EXTDISP_CALIB_ACT_NEW);
    mm = e.snapshot_machine();
    CHECK(!(mm.calib.flags & EXTDISP_CALIB_FLAG_HALF_BY_HAND) && (mm.calib.flags & EXTDISP_CALIB_FLAG_ZERO_FOUND) &&
          (mm.calib.flags & EXTDISP_CALIB_FLAG_ELECTRIC));
}

TEST(ext_display_calib_motor_hold_from_display) {
    CalibRig r([](Settings &st) { st.drive_type = 1; st.encoder_ppr = 50; st.sim_inputs = 1; st.speed_src = 3; st.sim_speed = 0.0f; });
    r.link_tick();
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_NEW)));
    auto& d = r.a->ext_display();
    auto beat = [&](std::uint8_t flags, std::uint8_t screen, float secs) {
        for (int k = 0; k < static_cast<int>(secs / 0.05f + 0.5f); ++k) {
            if (k % 4 == 0) hb_screen(d, static_cast<std::uint8_t>(k), flags, screen);
            r.link_tick();
            r.a->update(0.05f, app::HwInputs{});
        }
    };
    auto held = [&] {
        std::lock_guard<std::mutex> g(r.shared.lock);
        return r.shared.core.crank_held();
    };
    auto pwm = [&] {
        std::lock_guard<std::mutex> g(r.shared.lock);
        return r.shared.core.outputs().motor_pwm_pct[0];
    };
    // START a főképernyőn: semmi
    beat(EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_MAIN, 0.5f);
    CHECK(!held() && pwm() < 0.5f);
    // START a leforgatás képernyőn: forog, a számláló nő, a jelzők mutatják
    beat(EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_CALIB, 2.0f);
    CHECK(held() && pwm() > 1.0f && r.st().crank.counted_revs > 0.1f);
    auto mm = r.snapshot_machine();
    CHECK((mm.calib.flags & EXTDISP_CALIB_FLAG_MOTOR_RUNNING) && (mm.calib.flags & EXTDISP_CALIB_FLAG_ELECTRIC) &&
          mm.calib.counted_centirev > 10);
    // elengedés: azonnal megáll
    beat(0, EXTDISP_SCREEN_CALIB, 0.05f);
    CHECK(!held());
    beat(0, EXTDISP_SCREEN_CALIB, 0.4f);   // a motor a szokásos lassítással áll le (ahogy a VT-ről is)
    CHECK(pwm() < 0.5f);
    // újra START, majd STOP (bármelyik képernyőn)
    beat(EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_CALIB, 0.5f);
    CHECK(held());
    beat(EXTDISP_HB_FLAG_STOP, EXTDISP_SCREEN_MAIN, 0.05f);
    CHECK(!held());
    beat(0, EXTDISP_SCREEN_MAIN, 0.4f);
    // START, majd a szívverés kimarad: 600 ms után megáll
    beat(EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_CALIB, 0.5f);
    CHECK(held());
    // (valódi idő: a kimaradást az ISOBUS-óra méri)
    auto idle = [&](int ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        r.link_tick();
        r.a->update(0.05f, app::HwInputs{});
    };
    idle(350);   // 350 ms szívverés nélkül: még forog
    CHECK(held());
    idle(350);   // 700 ms: már áll
    CHECK(!held());
    // a VT-ről indított tartást a kijelző (START nélkül) nem engedi el
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        CHECK(r.shared.core.crank_hold(true, 0.6f));
    }
    beat(0, EXTDISP_SCREEN_CALIB, 0.2f);
    CHECK(held());
    {
        std::lock_guard<std::mutex> g(r.shared.lock);
        r.shared.core.crank_hold(false);
    }
    // a célfordulatnál (automatikus megállás) megáll, és tartott START mellett sem indul újra (17 fordulat)
    CHECK(ok(r.cmd(EXTDISP_CALIB_ACT_SELECT_TURNS, 2)) && ok(r.cmd(EXTDISP_CALIB_ACT_NEW)));
    beat(EXTDISP_HB_FLAG_START, EXTDISP_SCREEN_CALIB, 50.0f);
    CHECK(r.st().crank.target_reached && !held() && pwm() < 0.5f);
}

TEST(ext_display_tank_scale_as_shared_tank) {
    // tartálymérleg: a külső kijelző a mért tömeget kapja közös tartályként (töltöttség % ismeretlen)
    CalibRig r([](Settings &st) { st.tscale_enable = 1; st.tscale_factor = 1000.0f; st.tscale_offset = 0.0f; });
    auto mm = r.snapshot_machine();
    CHECK((mm.caps.features & EXTDISP_FEATURE_TANK) && mm.tank_n == 0);   // még nincs mérés
    app::HwInputs hw;
    hw.tscale_valid = true;
    hw.tscale_raw = 1234500.0f;   // 1234,5 kg
    r.run(1.0f, hw);
    mm = r.snapshot_machine();
    CHECK(mm.tank_n == 1 && mm.tanks[0].tank == EXTDISP_TANK_SHARED && mm.tanks[0].fill_percent == EXTDISP_FILL_UNKNOWN);
    CHECK(mm.tanks[0].remaining_hg >= 12340 && mm.tanks[0].remaining_hg <= 12350);
    // kikapcsolt mérleggel és töltetkövetés nélkül nincs tartály-funkció
    CalibRig n([](Settings &) {});
    mm = n.snapshot_machine();
    CHECK(!(mm.caps.features & EXTDISP_FEATURE_TANK) && mm.tank_n == 0);
}

TEST(core_crank_refusal_reasons) {
    // a mag a szöveg mellett okkódot is hagy (a VT / web üzenete változatlan)
    Settings st = default_settings();
    st.drive_type = 0;
    normalize(st);
    Seeder g;
    g.load(st, Persistent{});
    g.clear_refusal();
    CHECK(!g.crank_hold(true) && g.last_refusal() == Refusal::NotElectric);
    CHECK(std::string(g.status().message).find("elektromos") != std::string::npos);
    st.drive_type = 1;
    st.encoder_ppr = 50;
    normalize(st);
    Seeder e;
    e.load(st, Persistent{});
    e.set_master(true);
    e.clear_refusal();
    CHECK(!e.crank_hold(true) && e.last_refusal() == Refusal::Metering);
    e.set_master(false);
    CHECK(e.motor_tune_start(0));
    e.clear_refusal();
    CHECK(!e.crank_hold(true) && e.last_refusal() == Refusal::Tuning);
    e.motor_tune_stop();
    e.clear_refusal();
    CHECK(e.crank_hold(true) && e.last_refusal() == Refusal::None);
    CHECK(!e.crank_set_meter(1) && e.last_refusal() == Refusal::Busy);   // forgatás közben nem vált
    e.clear_refusal();
    CHECK(!e.crank_copy_to_other() && e.last_refusal() == Refusal::Busy);
    e.crank_hold(false);
}

int main() {
    for (auto &[name, fn] : registry()) {
        const int before = g_failures;
        fn();
        std::printf("%s %s\n", g_failures == before ? "[ OK ]" : "[HIBA]", name);
    }
    std::printf("\n%d ellenőrzés, %d hiba\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
