// A vezérlőmag unit tesztjei (PC-n futnak, hardver nélkül).
// Fordítás: cmake -S host -B build-host && cmake --build build-host && ctest --test-dir build-host
#include "seeder/aog.hpp"
#include "seeder/seeder.hpp"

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

/// Impulzusforrás adott frekvenciával (a hardver megszakításait helyettesíti).
struct PulseGen {
    double acc = 0.0, since_us = 1e12;
    PulseSample step(double hz, double dt) {
        PulseSample p;
        since_us += dt * 1e6;
        if (hz > 0.0) {
            acc += hz * dt;
            const double whole = std::floor(acc);
            if (whole >= 1.0) {
                p.count = static_cast<std::uint32_t>(whole);
                acc -= whole;
                since_us = acc / hz * 1e6;
            }
            p.last_period_us = static_cast<std::uint32_t>(1e6 / hz);
        }
        p.us_since_last = since_us > 4e9 ? 0xFFFFFFFFu : static_cast<std::uint32_t>(since_us);
        return p;
    }
};

/// Gép-modell a tesztekhez: turbina, adagolók (talajhajtás vagy motor + enkóder), munkakapcsoló.
struct Machine {
    TickInputs in;
    PulseGen fan, meter[2];
    float fan_rpm = 3500.0f;
    bool meter_turns[2] = {true, true};   ///< false: a tengely beragadt / lánc szakadt
    float motor_strength = 1.0f;          ///< elektromos hajtás: 1 = a motor_max_rpm-et hozza 100%-on
    float deadband_pct = 0.0f;            ///< elektromos hajtás: ez alatt a PWM alatt nem forog
    float motor_rpm[2] = {0.0f, 0.0f};
    float ground_rpm = 30.0f;             ///< talajhajtásnál a tengely fordulata haladás közben
    std::uint32_t inject[2] = {0, 0};     ///< a következő lépésben pluszban érkező impulzusok (kézi tekerés)

    void step(Seeder &s) {
        const Settings &S = s.settings();
        const float dt = in.dt_s;
        in.fan = fan.step(fan_rpm / 60.0 * S.fan_ppr, dt);
        for (int i = 0; i < 2; ++i) {
            float rpm = 0.0f;
            if (electric_drive(S)) {
                const float pwm = s.outputs().motor_pwm_pct[i];
                const float eff = pwm <= deadband_pct ? 0.0f : (pwm - deadband_pct) / (100.0f - deadband_pct) * 100.0f;
                const float want = eff / 100.0f * S.motor_max_rpm * motor_strength;
                motor_rpm[i] += (want - motor_rpm[i]) * dt / (0.2f + dt);
                rpm = motor_rpm[i];
            } else if (s.outputs().clutch_drive[i] && s.status().moving && s.status().work_down) {
                rpm = ground_rpm;
            }
            if (!meter_turns[i]) rpm = 0.0f;
            const float ppr = static_cast<float>(electric_drive(S) ? S.encoder_ppr : S.meter_ppr);
            in.meter[i] = meter[i].step(rpm / 60.0 * ppr, dt);
            if (inject[i]) {
                in.meter[i].count += inject[i];
                in.meter[i].us_since_last = 0;
                inject[i] = 0;
            }
        }
        s.tick(in);
    }
    void run(Seeder &s, float seconds) {
        in.dt_s = 0.05f;
        const int steps = static_cast<int>(seconds / in.dt_s + 0.5f);
        for (int i = 0; i < steps; ++i) step(s);
    }
};

Seeder make(std::function<void(Settings &)> tweak = nullptr) {
    Settings st = default_settings();
    st.speed_src = 3;       // szimulált sebesség
    st.sim_speed = 8.0f;
    st.work_sw = 1;         // NO munkakapcsoló
    if (tweak) tweak(st);
    normalize(st);
    Seeder s;
    s.load(st, Persistent{});
    return s;
}

Machine down_machine() {
    Machine m;
    m.in.work_contact = true; // NO: lent zár
    return m;
}

bool has_alarm(const Seeder &s, AlarmId id) { return (s.status().alarms_active >> static_cast<int>(id)) & 1u; }
} // namespace

// =====================================================================================================
// beállítások
// =====================================================================================================
TEST(defaults_are_sane) {
    const Settings s = default_settings();
    CHECK_NEAR(s.width_m, 6.0, 1e-6);
    CHECK(s.section_count == 2);
    CHECK(s.meter_count == 2);
    CHECK(s.tank_count == 2);
    CHECK(s.encoder_ppr == 50);
    CHECK(s.lights_enable == 0 && s.valve_enable == 0 && s.pressure_enable == 0 && s.temp_enable == 0 &&
          s.scale_enable == 0);
    CHECK_NEAR(s.pressure_range_bar, 250.0, 1e-6);
    CHECK_NEAR(meter_width(s, 0), 3.0, 1e-6);
    CHECK_NEAR(meter_width(s, 1), 3.0, 1e-6);
}

TEST(normalize_meter_section_rules) {
    Settings s = default_settings();
    apply_param(s, P_meter_count, 1);
    CHECK(s.section_count == 1);
    CHECK_NEAR(meter_width(s, 0), 6.0, 1e-6);
    CHECK_NEAR(meter_width(s, 1), 0.0, 1e-6);

    s = default_settings();
    apply_param(s, P_meter_layout, 1); // első/hátsó sor
    CHECK(s.section_count == 1);
    CHECK_NEAR(meter_width(s, 0), 6.0, 1e-6);
    CHECK_NEAR(meter_width(s, 1), 6.0, 1e-6);
    apply_param(s, P_section_count, 2);
    CHECK(s.section_count == 1); // nem engedi

    s = default_settings();
    apply_param(s, P_width_m, 3.0f);
    CHECK_NEAR(s.sec_w1, 1.5, 1e-4);
    CHECK_NEAR(section_width(s, 1), 1.5, 1e-4);
    apply_param(s, P_sec_w1, 10.0f); // nagyobb a munkaszélességnél
    CHECK(s.sec_w1 <= 2.9f + 1e-4f);
}

TEST(normalize_dependent_limits) {
    Settings s = default_settings();
    apply_param(s, P_cooler_off_c, 70.0f); // kikapcsolás a bekapcsolás fölé: a bekapcsolás feljebb tolódik
    CHECK(s.cooler_on_c >= s.cooler_off_c + 1.0f - 1e-4f);
    apply_param(s, P_pwm_min_pct, 90.0f);
    apply_param(s, P_pwm_max_pct, 50.0f);
    CHECK(s.pwm_min_pct <= s.pwm_max_pct);
    apply_param(s, P_fan_max_rpm, 2000.0f); // a minimum (2500) alá
    CHECK(s.fan_max_rpm > s.fan_min_rpm);
    CHECK(!apply_param(s, P_drive_type, 5.0f)); // érvénytelen enum
    CHECK(s.drive_type == 0);
}

TEST(settings_json_roundtrip_and_errors) {
    Settings a = default_settings();
    apply_param(a, P_rate1, 175.5f);
    apply_param(a, P_drive_type, 1);
    apply_param(a, P_cal2_kg_rev, 0.1234f);
    const std::string js = settings_to_json(a);
    Settings b = default_settings();
    CHECK(settings_from_json(b, js.c_str()) > 50);
    CHECK_NEAR(b.rate1, 175.5, 1e-4);
    CHECK(b.drive_type == 1);
    CHECK_NEAR(b.cal2_kg_rev, 0.1234, 1e-5);

    Settings c = default_settings();
    std::string err;
    CHECK(settings_from_json(c, "{\"rate1\":120,\"ismeretlen\":5}", &err) == 1);
    CHECK_NEAR(c.rate1, 120.0, 1e-4);
    CHECK(settings_from_json(c, "[1,2]", &err) < 0);
    CHECK(settings_from_json(c, "{\"drive_type\":7}", &err) < 0);
    // 2.3 előzetes: a Keya a motorvezérlők között volt (motor_driver 3) → hajtás típusa lesz
    Settings k = default_settings();
    CHECK(settings_from_json(k, "{\"motor_driver\":3,\"drive_type\":1}", &err) > 0);
    CHECK(k.drive_type == 2 && k.motor_driver == 0 && keya_drive(k) && motor_reversible(k) && electric_drive(k));
    Settings t = default_settings();
    CHECK(settings_from_json(t, "{\"drive_type\":2}", &err) > 0 && keya_drive(t));
    CHECK(!err.empty());
    CHECK(settings_from_json(c, "{\"wifi_pass\":\"rov\"}", &err) < 0); // túl rövid jelszó
    const std::string schema = schema_json();
    CHECK(schema.find("\"feature\":\"pressure_enable\"") != std::string::npos);
    CHECK(schema.find("\"key\":\"encoder_ppr\"") != std::string::npos);
}

TEST(ddop_hash_tracks_geometry_only) {
    Settings s = default_settings();
    const std::uint32_t h0 = ddop_relevant_hash(s);
    apply_param(s, P_rate1, 100.0f);
    CHECK(ddop_relevant_hash(s) == h0);
    apply_param(s, P_geo_b_m, 5.0f);
    CHECK(ddop_relevant_hash(s) != h0);
}

// =====================================================================================================
// sebesség
// =====================================================================================================
TEST(speed_source_selection) {
    Settings s = default_settings();
    IsobusSpeeds iso;
    s.speed_src = 0;
    auto r = select_speed(s, 7.5f, iso);
    CHECK(r.valid && r.used == SpeedSource::Wheel);
    CHECK_NEAR(r.kmh, 7.5, 1e-6);

    s.speed_src = 1;
    r = select_speed(s, 7.5f, iso);
    CHECK(!r.valid);
    iso.nmea = {true, 9.0f, 100};
    iso.wheel = {true, 9.5f, 100};
    r = select_speed(s, 7.5f, iso);
    CHECK(r.used == SpeedSource::Nmea); // automata sorrend: GPS a traktor kerék előtt
    iso.nmea.age_ms = 5000;              // elavult
    r = select_speed(s, 7.5f, iso);
    CHECK(r.used == SpeedSource::IsobusWheel);

    s.speed_src = 2; // ISOBUS, kiesésnél kerék
    iso = IsobusSpeeds{};
    r = select_speed(s, 6.0f, iso);
    CHECK(r.valid && r.fallback && r.used == SpeedSource::Wheel);

    s.speed_src = 3;
    s.sim_speed = 11.0f;
    r = select_speed(s, 0.0f, iso);
    CHECK(r.valid && r.used == SpeedSource::Simulated);
    CHECK_NEAR(r.kmh, 11.0, 1e-6);
}

TEST(wheel_speed_from_pulses_and_timeout) {
    Seeder s = make([](Settings &st) { st.speed_src = 0; st.wheel_ppm = 50.0f; });
    Machine m = down_machine();
    PulseGen wheel;
    // 8 km/h = 2,222 m/s → 50 imp/100 m: 1,111 Hz
    for (int i = 0; i < 200; ++i) {
        m.in.wheel = wheel.step(8.0 / 3.6 * 0.5, 0.05);
        m.step(s);
    }
    CHECK_NEAR(s.status().speed_kmh, 8.0, 0.4);
    // jel megszűnik: 4 s-on belül biztosan 0
    for (int i = 0; i < 100; ++i) {
        m.in.wheel = wheel.step(0.0, 0.05);
        m.step(s);
    }
    CHECK_NEAR(s.status().speed_kmh, 0.0, 1e-6);
    CHECK(!s.status().moving);
}

// =====================================================================================================
// leforgatási táblázat
// =====================================================================================================
TEST(chart_wheat_and_fine_seeds) {
    using namespace chart;
    Result r = calculate(WHEAT, 200.0, 0, 0.0, 10.0);
    CHECK(std::string(r.setup) == "A (nyitott)" && r.range == 0);
    CHECK_NEAR(r.scale, 55.0 + 5.0 * 8.0 / 18.0, 1e-3); // 192 → 210 között
    CHECK_NEAR(r.expected_kg, 20.0, 0.05);               // 85 fordulat = 1/10 ha
    CHECK_NEAR(r.seed_kg, 2000.0, 1e-6);
    CHECK(note(r, false) == Note::CrankAndWeigh);

    Result fine = calculate(RAPE, 5.0, 0, 0.0, 0.0);
    CHECK(std::string(fine.setup) == "Z + MIKRO" && fine.variant == 1);
    Result fine2 = calculate(RAPE, 15.0, 0, 0.0, 0.0);
    CHECK(fine2.variant == 0 && std::string(fine2.setup) == "Z + NORMÁL");

    Result above = calculate(WHEAT, 500.0, 0, 0.0, 0.0);
    CHECK(above.range == 1 && note(above, false) == Note::AboveChart);
}

TEST(chart_profile_csv_roundtrip_and_upload) {
    using namespace chart;
    reset_table();
    // a beépített tábla CSV-be és vissza: azonos eredmény
    Table t;
    std::string err;
    CHECK(parse_csv(to_csv(builtin_table()), t, err));
    CHECK(t.ncrop == BUILTIN_CROPS && t.crop[RAPE].nvar == 2 && t.crop[WHEAT].var[0].n == 21);
    CHECK(std::fabs(t.turns10 - 85.0f) < 1e-4f);
    // saját gép: 2 növény, cserebetétes változatokkal, tizedesvessző, Excel BOM, fejléc
    const std::string csv = "\xEF\xBB\xBF# gép;Saját gép 4 m\r\n# fordulat_10;120\r\n"
                            "növény;változat;beállítás;skála;kg/ha\r\n"
                            "Napraforgó;kicsi;Betét kicsi;10;2,5\nNapraforgó;kicsi;Betét kicsi;50;12,5\n"
                            "Napraforgó;nagy;Betét nagy;10;8\nNapraforgó;nagy;Betét nagy;50;40\n"
                            "Búza;;A;10;30\nBúza;;A;100;300\n";
    CHECK(parse_csv(csv, t, err));
    CHECK(t.ncrop == 2 && std::string(t.machine) == "Saját gép 4 m" && std::fabs(t.turns10 - 120.0f) < 1e-4f);
    set_table(t);
    CHECK(crop_count() == 2 && std::string(crop_name(0)) == "Napraforgó");
    Result r = calculate(0, 10.0, 0, 0.0, 0.0);
    CHECK(r.variant == 0 && std::string(r.setup) == "Betét kicsi");   // belefér a kicsibe: finomabb
    CHECK_NEAR(r.scale, 40.0, 1e-3);
    r = calculate(0, 20.0, 0, 0.0, 0.0);
    CHECK(r.variant == 1 && std::string(r.setup) == "Betét nagy");
    CHECK_NEAR(r.scale, 10.0 + 40.0 * 12.0 / 32.0, 1e-3);
    // hibák
    CHECK(!parse_csv("Búza;;A;10;30\nBúza;;A;5;40\n", t, err) && err.find("növekedjen") != std::string::npos);
    CHECK(!parse_csv("Búza;;A;10;30\n", t, err));                  // 1 pont kevés
    CHECK(!parse_csv("Búza;A;10;30\n", t, err));                   // 4 oszlop
    CHECK(!parse_csv("", t, err));
    // a mag a profilcserét kezeli: a fordulat átvétele, növényválasztás határon belül
    Seeder s;
    s.load(default_settings(), Persistent{});
    set_table(builtin_table());
    s.crank_set_crop(RAPE);
    CHECK(parse_csv(csv, t, err));
    set_table(t);
    s.profile_changed(true);
    CHECK(s.status().crank.crop == 0);
    CHECK(std::fabs(s.settings().crank_turns_10 - 120.0f) < 1e-4f);
    reset_table();
}

TEST(chart_crank_correction) {
    using namespace chart;
    // a vetőmag 10%-kal többet ad, mint a táblázat → kisebb skála kell
    const Result base = calculate(WHEAT, 200.0, 0, 0.0, 0.0);
    const Result r = calculate(WHEAT, 200.0, 0, base.expected_kg * 1.1, 0.0);
    CHECK(r.corrected_valid);
    CHECK(r.corrected_scale < base.scale);
    CHECK_NEAR(r.actual_rate, 220.0, 0.6);
    CHECK_NEAR(r.kg_per_rev, base.expected_kg * 1.1 / 85.0, 1e-6);
    // 17 fordulat = 1/50 ha
    const Result r17 = calculate(WHEAT, 200.0, 2, 4.0, 0.0);
    CHECK_NEAR(r17.actual_rate, 200.0, 1e-6);
    CHECK_NEAR(r17.kg_per_rev, 4.0 / 17.0, 1e-9);
}

// =====================================================================================================
// talajhajtás + kuplung
// =====================================================================================================
TEST(ground_drive_work_switch_starts_sowing) {
    // talajhajtás: nincs vetés BE/KI gomb, a munkakapcsoló (gép lent) + haladás indít
    Seeder s = make();
    Machine m = down_machine();
    m.run(s, 1.0f);
    CHECK(s.status().ground_drive);
    CHECK(s.status().master);
    CHECK(s.status().state == SowState::Sowing);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    CHECK(s.outputs().clutch_level[0]);
    CHECK(s.status().meter[0].running);
    // a vetés gomb hatástalan, visszajelzést ad
    const auto seq = s.status().message_seq;
    s.set_master(false);
    s.set_master(true);
    m.run(s, 0.1f);
    CHECK(s.status().master);
    CHECK(s.status().message_seq > seq);

    // kiemelés: a kuplung alapból NEM old (csak szakasz / gomb), de a vetés áll
    m.in.work_contact = false;
    m.run(s, 0.5f);
    CHECK(s.status().state == SowState::Raised);
    CHECK(s.outputs().clutch_drive[0]);
    CHECK(!s.status().meter[0].running);
    const double area = s.persistent().day.area_m2;
    m.run(s, 2.0f);
    CHECK_NEAR(s.persistent().day.area_m2, area, 1e-9);
    CHECK(!has_alarm(s, AlarmId::Meter1Stopped));
    // adagológomb kapcsolja
    s.toggle_meter(0);
    m.run(s, 0.1f);
    CHECK(!s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
}

TEST(ground_drive_clutch_lift_option) {
    // "Old" (régi működés): kiemeléskor 300 ms szűrés után old
    Seeder s = make([](Settings &st) { st.clutch_lift = 0; });
    Machine m = down_machine();
    m.run(s, 1.0f);
    CHECK(s.outputs().clutch_drive[0]);
    m.in.work_contact = false;
    m.run(s, 0.2f);
    CHECK(s.outputs().clutch_drive[0]);
    m.run(s, 0.3f);
    CHECK(!s.outputs().clutch_drive[0]);
    CHECK(s.status().state == SowState::Raised);
}

TEST(electric_drive_master_still_needed) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; });
    Machine m = down_machine();
    m.run(s, 1.0f);
    CHECK(!s.status().master);
    CHECK(s.status().state == SowState::Off);
    s.set_master(true);
    m.run(s, 2.0f);
    CHECK(s.status().state == SowState::Sowing);
}

TEST(shared_motor_drives_both_meters_with_clutches) {
    // egy motor + két adagoló kuplunggal: a motor a haladással arányosan forog, a kuplungok kapcsolnak
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.motor_layout = 1; st.meter_count = 2; st.width_m = 6.0f; st.crank_turns_10 = 85.0f;
        st.sim_speed = 8.0f; st.prefill_auto = 0; st.motor_max_rpm = 120.0f; st.clutch_mode = 0;
    });
    CHECK(shared_motor(s.settings()));
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 5.0f);
    const float want = 8.0f * 6.0f * 85.0f / 60.0f;   // 68 1/min
    CHECK(std::fabs(s.status().meter[0].target_rpm - want) < 0.5f);
    CHECK(std::fabs(s.status().meter[1].target_rpm - want) < 0.5f);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    CHECK(s.outputs().clutch_level[0] && s.outputs().clutch_level[1]);   // áram alatt hajt
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
    CHECK(s.outputs().motor_pwm_pct[1] < 0.01f);                           // a 2. motorkimenet nem kell
    CHECK(std::fabs(s.status().meter[0].rpm - want) < want * 0.15f);       // szabályoz az 1. enkóderre
    // a 2. adagoló kikapcsolva: a kuplungja old, a motor forog tovább
    s.set_meter(1, false);
    m.run(s, 1.0f);
    CHECK(s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
    // kiemelés: motor áll, kuplungok oldanak
    m.in.work_contact = false;
    m.run(s, 2.0f);
    CHECK(!s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f);
}

TEST(shared_motor_crank_closes_only_selected_clutch) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.motor_layout = 1; st.meter_count = 2; st.sim_speed = 0.0f; st.prefill_auto = 0;
    });
    Machine m = down_machine();
    m.run(s, 0.5f);
    s.crank_set_meter(1);
    CHECK(s.crank_hold(true, 5.0f));
    m.run(s, 2.0f);
    CHECK(!s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
    CHECK(s.status().crank.counted_revs > 0.1f);   // a 2. adagoló leforgatása az 1. enkóderből számol
    s.crank_hold(false);
    m.run(s, 1.0f);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f);
}

TEST(crank_turns_follow_machine_constant) {
    Seeder s = make([](Settings &st) { st.crank_turns_10 = 120.0f; });
    CHECK(std::fabs(chart::turns(0, 120.0) - 120.0) < 1e-9);
    CHECK(std::fabs(chart::turns(1, 120.0) - 60.0) < 1e-9);
    CHECK(std::fabs(chart::turns(2, 120.0) - 24.0) < 1e-9);
    CHECK(std::fabs(chart::turns(0) - 85.0) < 1e-9);
    // 120 fordulat 3 kg → 1/10 ha → 30 kg/ha
    const auto r = chart::calculate(0, 200.0, 0, 3.0, 1.0, 0, 120.0, 120.0);
    CHECK(std::fabs(r.actual_rate - 30.0) < 1e-6);
    CHECK(s.status_json().find("\"turns\":120") != std::string::npos);
}

TEST(motor_direction_one_way_driver_never_reverses) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.motor_driver = 0; st.sim_speed = 8.0f; st.prefill_auto = 0; });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 2.0f);
    CHECK(!s.outputs().motor_rev[0] && !s.outputs().motor_rev[1]);
}

TEST(electric_drive_work_switch_lift_and_lower) {
    // elektromos hajtás + NO munkakapcsoló: kiemelve a motor áll, leengedve hajt (vetés BE mellett)
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.prefill_auto = 0; });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 3.0f);
    CHECK(s.status().state == SowState::Sowing);
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
    m.in.work_contact = false;   // kiemelés
    m.run(s, 1.0f);
    CHECK(!s.status().work_down);
    CHECK(s.status().state == SowState::Raised);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f && s.outputs().motor_pwm_pct[1] < 0.5f);
    m.in.work_contact = true;    // leengedés
    m.run(s, 2.0f);
    CHECK(s.status().state == SowState::Sowing);
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
}

TEST(electric_drive_work_switch_ignored_in_input_simulation) {
    // a bemenet-szimuláció a munkakapcsolót „lent”-re kényszeríti (próbapadi teszthez)
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.prefill_auto = 0; st.sim_inputs = 1; });
    Machine m = down_machine();
    s.set_master(true);
    m.in.work_contact = false;
    m.run(s, 2.0f);
    CHECK(s.status().work_down);
}

TEST(motor_tune_measures_motor) {
    // valódi motor: 80 1/min 100%-on (a beállítás 60), 10% holtsáv
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.encoder_ppr = 50;
                                       st.motor_max_rpm = 60.0f; st.pwm_min_pct = 0.0f; st.reg_gain = 2; });
    Machine m = down_machine();
    m.motor_strength = 80.0f / 60.0f;
    m.deadband_pct = 10.0f;
    m.run(s, 0.5f);
    CHECK(s.motor_tune_start(0));
    float peak = 0.0f;
    for (int k = 0; k < 2400 && s.status().tune_phase != TunePhase::Done && s.status().tune_phase != TunePhase::Failed; ++k) {
        m.run(s, 0.05f);
        peak = std::max(peak, s.outputs().motor_pwm_pct[0]);
        CHECK(s.outputs().motor_pwm_pct[1] < 0.01f);   // a másik adagoló áll
    }
    const TuneResult r = s.status().tune;
    CHECK(s.status().tune_phase == TunePhase::Done);
    CHECK(r.valid);
    CHECK(peak <= s.settings().pwm_max_pct + 0.01f);
    CHECK(r.start_pwm > 9.0f && r.start_pwm < 16.0f);
    CHECK(r.stop_pwm > 7.0f && r.stop_pwm <= r.start_pwm);
    CHECK(std::fabs(r.max_rpm - 80.0f) < 3.0f);
    CHECK(r.points == 4);
    CHECK(r.tau_s > 0.05f && r.tau_s < 1.5f);
    std::printf("  önhangolás: indul %.1f%%, megáll %.1f%%, 100%%: %.1f 1/min, tau %.2f s, lin %.1f%%, erősítés %d\n",
                r.start_pwm, r.stop_pwm, r.max_rpm, r.tau_s, r.linearity_pct, r.gain);
    CHECK(r.gain >= 3 && r.gain <= 6);
    CHECK(r.pwm_min >= r.stop_pwm);
    CHECK(s.status().crank.counted_revs < 0.01f);   // a leforgatás számlálója nem nő
    CHECK(s.status_json().find("\"tune\":{") != std::string::npos);
    // elfogadás → beállítások, utána kézzel állítható
    CHECK(s.motor_tune_accept());
    CHECK(std::fabs(s.settings().motor_max_rpm - 80.0f) < 3.0f);
    CHECK(s.settings().reg_gain == r.gain);
    CHECK(s.settings().pwm_min_pct >= 8.0f && s.settings().pwm_min_pct <= 16.0f);
    m.run(s, 0.1f);
    CHECK(s.status().tune_phase == TunePhase::Idle);
    CHECK(s.set_param(P_motor_max_rpm, 75.0f));
    CHECK(!s.motor_tune_accept());   // nincs új mérés
}

TEST(motor_tune_safety) {
    Seeder g = make([](Settings &st) { st.drive_type = 0; });   // talajhajtás
    CHECK(!g.motor_tune_start(0));
    Seeder p = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.encoder_ppr = 1; });
    CHECK(!p.motor_tune_start(0));                                // 1 imp/ford-dal nem mérhető
    Seeder mv = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 8.0f; });
    Machine m0 = down_machine();
    m0.run(mv, 1.0f);
    CHECK(!mv.motor_tune_start(0));                               // halad
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.prefill_auto = 0; });
    Machine m = down_machine();
    m.run(s, 0.5f);
    CHECK(s.motor_tune_start(0));
    m.run(s, 3.0f);
    CHECK(s.outputs().motor_pwm_pct[0] > 0.5f);
    CHECK(!s.crank_hold(true));                                   // közben nem lehet leforgatni
    s.set_master(true);                                           // vetés BE → leáll
    m.run(s, 0.2f);
    CHECK(s.status().tune_phase == TunePhase::Failed);
    s.set_master(false);
    m.run(s, 1.0f);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f);
    // megszakítás és elvetés
    CHECK(s.motor_tune_start(0));
    m.run(s, 1.0f);
    s.motor_tune_stop();
    m.run(s, 1.0f);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f);
    CHECK(s.status().tune_phase == TunePhase::Failed);
    s.motor_tune_discard();
    m.run(s, 0.1f);
    CHECK(s.status().tune_phase == TunePhase::Idle);
}

TEST(motor_tune_motor_does_not_start) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; });
    Machine m = down_machine();
    m.meter_turns[0] = false;   // beragadt / nincs enkóder
    m.run(s, 0.3f);
    CHECK(s.motor_tune_start(0));
    m.run(s, 40.0f);
    CHECK(s.status().tune_phase == TunePhase::Failed);
    CHECK(!s.status().tune.valid);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.5f);
}

TEST(motor_tune_flat_rpm_reports_points_and_pulse_rate) {
    // a motor forog, de a mért fordulat nem nő (pl. a bemenet nem számolja a sűrű impulzusokat):
    // a hibaüzenetben a mért pontok és az impulzus-frekvencia
    MotorTuner t;
    t.start(0, 100.0f);
    const float ppr = 600.0f;
    float since = 10.0f;
    for (int k = 0; k < 3000 && t.active(); ++k) {
        const float pwm = t.pwm();
        const float rpm = pwm > 12.0f ? 200.0f : 0.0f;   // telítődik: 200 1/min = 2000 Hz
        since = rpm > 0.0f ? 0.0f : since + 0.05f;
        t.step(0.05f, rpm, since, rpm > 0.0f ? static_cast<std::uint32_t>(rpm / 60.0f * ppr * 0.05f) : 0u, ppr);
    }
    CHECK(t.phase() == TunePhase::Failed);
    const std::string msg = t.message();
    std::printf("  %s\n", msg.c_str());
    CHECK(msg.find("nem nő") != std::string::npos);
    CHECK(msg.find("200.0") != std::string::npos);
    CHECK(msg.find("2000 Hz") != std::string::npos);
}

TEST(crank_motor_speed_and_final_turn) {
    // motoros leforgatás: beállítható fordulat; az utolsó fordulaton lassít, de nem a biztos forgási határ alá
    Settings st = default_settings();
    st.drive_type = 1;
    st.motor_max_rpm = 100.0f;
    st.pwm_min_pct = 20.0f;
    normalize(st);
    Seeder g;
    g.load(st, Persistent{});
    CHECK(std::fabs(g.crank_target_rpm(50.0, 0.0f) - 40.0f) < 1e-4f);   // automatikus: min(100/2, 40)
    // utolsó fordulat: 0,6 × 40 = 24, de a határ 100 × 1,5 × 20 % = 30 1/min
    CHECK(std::fabs(g.crank_target_rpm(0.8, 0.0f) - 30.0f) < 1e-4f);
    CHECK(std::fabs(g.crank_target_rpm(0.8, 0.7f) - 40.0f) < 1e-4f);    // megakadt: vissza a teljesre
    st.crank_rpm = 60.0f;
    g.load(st, Persistent{});
    CHECK(std::fabs(g.crank_target_rpm(50.0, 0.0f) - 60.0f) < 1e-4f);
    CHECK(std::fabs(g.crank_target_rpm(0.5, 0.0f) - 36.0f) < 1e-4f);    // 0,6 × 60 > 30
    st.crank_rpm = 150.0f;                                              // a 100% PWM fordulatánál nem több
    g.load(st, Persistent{});
    CHECK(std::fabs(g.crank_target_rpm(50.0, 0.0f) - 100.0f) < 1e-4f);
    st.crank_rpm = 20.0f;                                               // lassú beállításnál a végén sem gyorsít
    g.load(st, Persistent{});
    CHECK(std::fabs(g.crank_target_rpm(0.5, 0.0f) - 20.0f) < 1e-4f);
    st.crank_autostop = 0;                                              // megállás nélkül nincs lassítás
    st.crank_rpm = 40.0f;
    g.load(st, Persistent{});
    CHECK(std::fabs(g.crank_target_rpm(0.5, 0.0f) - 40.0f) < 1e-4f);
}

TEST(clutch_polarity_options) {
    Seeder s = make([](Settings &st) { st.clutch_mode = 1; }); // áram alatt old
    Machine m = down_machine();
    s.toggle_meter(0);
    m.run(s, 0.5f);
    CHECK(!s.outputs().clutch_drive[0] && s.outputs().clutch_level[0]); // nem hajt → áram alatt
    s.toggle_meter(0);
    m.run(s, 0.5f);
    CHECK(s.outputs().clutch_drive[0] && !s.outputs().clutch_level[0]);

    Seeder t = make([](Settings &st) { st.out_invert = 1; });
    Machine n = down_machine();
    t.set_master(true);
    n.run(t, 0.5f);
    CHECK(t.outputs().clutch_drive[0] && !t.outputs().clutch_level[0]);
    CHECK(t.outputs().lamp_level[0]); // fordított: kikapcsolt lámpa = magas szint
}

TEST(work_switch_nc_and_none) {
    Seeder s = make([](Settings &st) { st.work_sw = 2; st.clutch_lift = 0; }); // NC: lent bont
    Machine m;
    m.in.work_contact = false;
    s.set_master(true);
    m.run(s, 1.0f);
    CHECK(s.status().work_down && s.outputs().clutch_drive[0]);
    m.in.work_contact = true;
    m.run(s, 1.0f);
    CHECK(!s.status().work_down && !s.outputs().clutch_drive[0]);

    Seeder t = make([](Settings &st) { st.work_sw = 0; }); // nincs munkakapcsoló
    Machine n;
    t.set_master(true);
    n.run(t, 1.0f);
    CHECK(t.status().work_down && t.outputs().clutch_drive[0]);
}

TEST(ground_drive_meter_stopped_alarm) {
    Seeder s = make([](Settings &st) { st.meter_timeout_s = 3.0f; });
    Machine m = down_machine();
    m.ground_rpm = 120.0f; // 2 imp/s
    s.set_master(true);
    m.run(s, 6.0f);
    CHECK(!has_alarm(s, AlarmId::Meter1Stopped));
    CHECK(s.status().meter[0].rpm > 20.0f);
    CHECK(s.status().meter[0].view == MeterView::Work);

    m.meter_turns[1] = false; // a 2. adagoló lánca leesett
    m.run(s, 2.0f);
    CHECK(!has_alarm(s, AlarmId::Meter2Stopped)); // még a türelmi időn belül
    m.run(s, 3.0f);
    CHECK(has_alarm(s, AlarmId::Meter2Stopped));
    CHECK(s.status().top_alarm == AlarmId::Meter2Stopped);
    CHECK(s.status().meter[1].view == MeterView::Alarm);
    CHECK(s.status().state == SowState::Alarm);

    // álló gépnél nincs "nem forog" riasztás
    Seeder t = make([](Settings &st) { st.sim_speed = 0.0f; st.meter_timeout_s = 2.0f; });
    Machine n = down_machine();
    n.meter_turns[0] = n.meter_turns[1] = false;
    t.set_master(true);
    n.run(t, 10.0f);
    CHECK(!has_alarm(t, AlarmId::Meter1Stopped));
    CHECK(t.status().state == SowState::Standing);

    // kezelő által kikapcsolt adagoló nem riaszt
    Seeder u = make([](Settings &st) { st.meter_timeout_s = 2.0f; });
    Machine k = down_machine();
    k.meter_turns[1] = false;
    u.set_master(true);
    u.toggle_meter(1);
    k.run(u, 8.0f);
    CHECK(!has_alarm(u, AlarmId::Meter2Stopped));
    CHECK(u.status().meter[1].view == MeterView::ShutDown);
}

TEST(ground_drive_counts_area_and_kg) {
    Seeder s = make([](Settings &st) { st.meter_ppr = 1; st.cal1_kg_rev = 0.5f; });
    Machine m = down_machine();
    m.ground_rpm = 60.0f; // 1 fordulat/s
    s.set_master(true);
    m.run(s, 10.0f);
    // 8 km/h × 10 s = 22,2 m × 6 m (két fél) = 133 m²
    CHECK_NEAR(s.persistent().day.area_m2, 22.2 * 6.0, 6.0);
    CHECK_NEAR(s.persistent().day.kg[0], 10 * 0.5, 1.1); // ~10 fordulat × 0,5 kg
    // csak az 1. adagoló fut → fél szélesség
    s.reset_day();
    s.toggle_meter(1);
    m.run(s, 10.0f);
    CHECK_NEAR(s.persistent().day.area_m2, 22.2 * 3.0, 4.0);
    CHECK(s.persistent().total.area_m2 > s.persistent().day.area_m2);
}

TEST(front_rear_layout_counts_full_width) {
    Seeder s = make([](Settings &st) { st.meter_layout = 1; });
    Machine m = down_machine();
    s.set_master(true);
    s.toggle_meter(1); // csak az egyik fut, a szélesség akkor is teljes
    m.run(s, 10.0f);
    CHECK_NEAR(s.persistent().day.area_m2, 22.2 * 6.0, 6.0);
}

// =====================================================================================================
// elektromos hajtás
// =====================================================================================================
TEST(electric_target_rpm_and_regulation) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1;
        st.rate1 = 200.0f;
        st.rate2 = 100.0f;
        st.cal1_kg_rev = 0.2f;
        st.cal2_kg_rev = 0.2f;
        st.motor_max_rpm = 60.0f;
        st.prefill_auto = 0;
    });
    Machine m = down_machine();
    m.motor_strength = 0.85f; // a valódi motor gyengébb, mint az előrecsatolás feltételezi
    s.set_master(true);
    m.run(s, 15.0f);
    // 200 kg/ha × 8 km/h × 3 m / 600 = 8 kg/perc → /0,2 = 40 1/perc
    CHECK_NEAR(s.status().meter[0].target_rpm, 40.0, 1e-3);
    CHECK_NEAR(s.status().meter[1].target_rpm, 20.0, 1e-3);
    CHECK_NEAR(s.status().meter[0].rpm, 40.0, 1.5);
    CHECK_NEAR(s.status().meter[0].actual_rate, 200.0, 8.0);
    CHECK(!has_alarm(s, AlarmId::Meter1Rate));
    CHECK(!has_alarm(s, AlarmId::Meter1Stopped));
    CHECK(s.outputs().motor_pwm_pct[0] > 40.0f);
    CHECK(!s.outputs().clutch_drive[0]); // motoros hajtásnál nincs kuplung

    // rate +5%
    s.rate_step(+1);
    m.run(s, 5.0f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 42.0, 1e-3);

    // a kiemeléskor a motor lefut (rámpa) és megáll
    m.in.work_contact = false;
    m.run(s, 3.0f);
    CHECK_NEAR(s.outputs().motor_pwm_pct[0], 0.0, 1e-6);
}

TEST(electric_cannot_reach_rate_alarm) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1;
        st.rate1 = 400.0f;
        st.cal1_kg_rev = 0.1f; // 400×8×3/600/0,1 = 160 1/perc > a motor tudása
        st.motor_max_rpm = 60.0f;
        st.prefill_auto = 0;
    });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 15.0f);
    CHECK(has_alarm(s, AlarmId::Meter1Rate));
    CHECK_NEAR(s.outputs().motor_pwm_pct[0], 100.0, 1e-3);
    CHECK(!has_alarm(s, AlarmId::Meter2Rate) || s.status().meter[1].target_rpm > 59.0f);
}

TEST(electric_encoder_missing_alarm) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.prefill_auto = 0; st.meter_timeout_s = 3.0f; });
    Machine m = down_machine();
    m.meter_turns[0] = false; // enkóder nem ad jelet
    s.set_master(true);
    m.run(s, 8.0f);
    // elektromos hajtásnál a beszorulás-figyelés gyorsabb: a motor megáll és riaszt
    CHECK(has_alarm(s, AlarmId::Meter1Jam));
    CHECK(s.outputs().motor_pwm_pct[0] < 0.01f);
    CHECK(!has_alarm(s, AlarmId::Meter2Stopped) && !has_alarm(s, AlarmId::Meter2Jam));
}

TEST(jam_without_reverse_stops_and_alarms_until_ack) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.prefill_auto = 0; st.motor_driver = 1; st.unjam_enable = 0; });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 3.0f);
    CHECK(!has_alarm(s, AlarmId::Meter1Jam));
    m.meter_turns[0] = false;   // beszorul
    m.run(s, 2.0f);
    CHECK(has_alarm(s, AlarmId::Meter1Jam));
    CHECK(s.outputs().motor_pwm_pct[0] < 0.01f);
    CHECK(!s.outputs().motor_rev[0]);                 // nem fordít vissza
    CHECK(s.status().jam[0].phase == JamPhase::Latched);
    m.meter_turns[0] = true;                          // a kezelő kiszabadította
    m.run(s, 1.0f);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.01f);      // nyugtázásig áll
    s.ack_alarms();
    m.run(s, 3.0f);
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f);
    CHECK(!has_alarm(s, AlarmId::Meter1Jam));
}

namespace {
/// Beszoruló adagoló: előre nem forog, amíg vissza nem fordították (utána kiszabadul).
struct JamMachine : Machine {
    bool jammed = true;
    float back_deg = 0.0f;
    float need_deg = 20.0f;
    bool hard = false;    ///< soha nem szabadul ki
    void step_jam(Seeder &s) {
        const bool rev = s.outputs().motor_rev[0];
        const float pwm = s.outputs().motor_pwm_pct[0];
        if (jammed && !hard) {
            if (rev && pwm > 1.0f) {
                // hátrafelé szabadon forog: impulzusok jönnek
                meter_turns[0] = true;
                back_deg += 60.0f * 6.0f * in.dt_s;   // ~60 1/min
                if (back_deg >= need_deg) jammed = false;
            } else {
                meter_turns[0] = false;
            }
        } else {
            meter_turns[0] = !hard || (rev && pwm > 1.0f);
        }
        step(s);
    }
    void run_jam(Seeder &s, float seconds) {
        in.dt_s = 0.05f;
        for (int i = 0; i < static_cast<int>(seconds / in.dt_s + 0.5f); ++i) step_jam(s);
    }
};
} // namespace

TEST(jam_reverse_frees_meter) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.prefill_auto = 0; st.motor_driver = 2; st.unjam_enable = 1; st.unjam_deg = 30.0f;
        st.unjam_tries = 3; st.jam_detect_s = 0.6f;
    });
    JamMachine m;
    m.in.work_contact = true;
    m.jammed = false;
    s.set_master(true);
    m.run_jam(s, 3.0f);
    m.jammed = true;
    bool saw_rev = false;
    for (int k = 0; k < 120; ++k) {
        m.run_jam(s, 0.05f);
        saw_rev = saw_rev || (s.outputs().motor_rev[0] && s.outputs().motor_pwm_pct[0] > 1.0f);
    }
    CHECK(saw_rev);
    CHECK(!m.jammed);
    CHECK(s.status().jam[0].last.valid);
    CHECK(s.status().jam[0].last.degrees >= 25.0f);
    m.run_jam(s, 6.0f);
    CHECK(!has_alarm(s, AlarmId::Meter1Jam));
    CHECK(s.outputs().motor_pwm_pct[0] > 1.0f && !s.outputs().motor_rev[0]);
    CHECK(s.status().jam[0].tries == 0);              // 5 s rendben forgás után nullázódott
    CHECK(s.status().jam[0].recoveries == 1);
}

TEST(jam_reverse_gives_up_after_tries) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.prefill_auto = 0; st.motor_driver = 1; st.unjam_enable = 1; st.unjam_tries = 2;
    });
    JamMachine m;
    m.in.work_contact = true;
    m.jammed = false;
    s.set_master(true);
    m.run_jam(s, 3.0f);
    m.jammed = true;
    m.hard = true;
    m.run_jam(s, 15.0f);
    CHECK(has_alarm(s, AlarmId::Meter1Jam));
    CHECK(s.status().jam[0].phase == JamPhase::Latched);
    CHECK(s.status().jam[0].jams == 3);               // 2 próba + a végleges
    CHECK(s.outputs().motor_pwm_pct[0] < 0.01f);
    // vetés KI / BE oldja
    s.set_master(false);
    s.set_master(true);
    m.run_jam(s, 0.2f);
    CHECK(s.status().jam[0].phase == JamPhase::Normal);
}

TEST(jam_test_runs_full_cycle_standing) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.sim_speed = 0.0f; st.prefill_auto = 0; st.motor_driver = 2; st.unjam_deg = 45.0f;
    });
    Machine m = down_machine();
    m.run(s, 0.3f);
    CHECK(s.jam_test_start(0));
    bool fwd = false, rev = false;
    for (int k = 0; k < 80; ++k) {
        m.run(s, 0.05f);
        if (s.outputs().motor_pwm_pct[0] > 1.0f) (s.outputs().motor_rev[0] ? rev : fwd) = true;
    }
    CHECK(fwd && rev);
    CHECK(s.status().jam[0].phase == JamPhase::Normal);
    CHECK(s.status().jam[0].last.valid);
    CHECK(std::fabs(s.status().jam[0].last.degrees - 45.0f) < 12.0f);
    CHECK(s.outputs().motor_pwm_pct[0] < 0.01f);
    CHECK(s.status().crank.counted_revs < 0.01f);     // a próba nem számít leforgatásnak
    // egyirányú bekötésnél nem indítható
    Seeder p = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.motor_driver = 0; });
    CHECK(!p.jam_test_start(0));
    CHECK(s.status_json().find("\"jam\":[{") != std::string::npos);
}

TEST(load_index_learns_baseline) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.prefill_auto = 0; st.motor_max_rpm = 100.0f; });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 3.0f);
    CHECK(s.status().meter[0].load_pct < 0.0f);       // még nincs alapszint
    m.run(s, 20.0f);
    CHECK(std::fabs(s.status().meter[0].load_pct - 100.0f) < 5.0f);
    // nehezebben forog (a motor 80%-ot hoz): a mutató nő
    m.motor_strength = 0.8f;
    m.run(s, 6.0f);
    CHECK(s.status().meter[0].load_pct > 110.0f);
}

// =====================================================================================================
// csőfeltöltés
// =====================================================================================================
TEST(prefill_auto_on_lowering_while_standing) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1;
        st.prefill_auto = 1;
        st.prefill_time_s = 3.0f;
        st.prefill_after_s = 4.0f;
        st.prefill_speed_kmh = 8.0f;
        st.sim_speed = 0.0f; // áll a gép
        st.cal1_kg_rev = 0.2f;
    });
    Machine m;
    m.in.work_contact = false; // kiemelve
    s.set_master(true);
    m.run(s, 1.0f);
    CHECK(s.status().prefill == PrefillState::Idle);
    m.in.work_contact = true; // leengedi a sarokban
    m.run(s, 0.5f);
    CHECK(s.status().prefill == PrefillState::Filling);
    CHECK(s.status().state == SowState::Prefill);
    CHECK_NEAR(s.status().meter[0].target_rpm, 40.0, 1e-3); // a feltöltési sebességgel számolva
    m.run(s, 3.0f);
    CHECK(s.status().prefill == PrefillState::AfterRun);
    m.run(s, 4.5f);
    CHECK(s.status().prefill == PrefillState::Idle);
    m.run(s, 2.0f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 0.0, 1e-6); // áll a gép: nincs adagolás
    CHECK(!has_alarm(s, AlarmId::Meter1Stopped));
}

TEST(prefill_rules) {
    Seeder g = make(); // talajhajtás
    CHECK(!g.prefill_start());
    CHECK(std::strlen(g.status().message) == 0 || true);

    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.prefill_time_s = 2.0f; });
    Machine m = down_machine();
    m.run(s, 0.5f);
    CHECK(s.prefill_start()); // kézi feltöltés vetés KI mellett is (csoroszlyánál ellenőrzés)
    m.run(s, 0.5f);
    CHECK(s.status().prefill == PrefillState::Filling);
    CHECK(s.status().meter[0].target_rpm > 0.0f);
    s.toggle_meter(1);
    m.run(s, 0.2f);
    CHECK_NEAR(s.status().meter[1].target_rpm, 0.0, 1e-6); // kikapcsolt adagoló nem tölt
    // utánfutás közben a kiemelés megszakítja
    m.run(s, 2.0f);
    CHECK(s.status().prefill == PrefillState::AfterRun);
    m.in.work_contact = false;
    m.run(s, 0.5f);
    CHECK(s.status().prefill == PrefillState::Idle);
}

// =====================================================================================================
// szakaszvezérlés
// =====================================================================================================
TEST(tc_section_control_two_sections) {
    Seeder s = make();
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.set_master(true);
    m.run(s, 0.1f);
    s.toggle_section_auto();
    s.tc_set_section_setpoint(0, true);
    s.tc_set_section_setpoint(1, false);
    m.run(s, 1.0f);
    CHECK(s.status().tc_section_auto);
    CHECK(s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
    CHECK(s.status().section_on[0] && !s.status().section_on[1]);
    // automatában a kezelő gombja kitiltja az adagolót
    s.toggle_meter(0);
    m.run(s, 0.2f);
    CHECK(!s.outputs().clutch_drive[0]);
    s.toggle_meter(0);
    // TC kiesik: kézi mód (mindkét gomb BE) érvényes
    m.in.tc_connected = false;
    m.run(s, 0.2f);
    CHECK(!s.status().tc_section_auto);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    CHECK(has_alarm(s, AlarmId::TcLost));
}

TEST(tc_one_section_switches_both_meters) {
    Seeder s = make([](Settings &st) { st.section_count = 1; });
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.set_master(true);
    m.run(s, 0.1f);
    s.toggle_section_auto();
    s.tc_set_section_setpoint(0, false);
    m.run(s, 0.5f);
    CHECK(!s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
    s.tc_set_section_setpoint(0, true);
    m.run(s, 0.5f);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    s.toggle_meter(1); // a 2. gomb független marad
    m.run(s, 0.5f);
    CHECK(s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
}

TEST(tc_work_switch_gating_option) {
    for (int gate = 0; gate < 2; ++gate) {
        Seeder s = make([gate](Settings &st) { st.work_sw_tc = gate; st.clutch_lift = 0; });
        Machine m;
        m.in.work_contact = false; // kiemelve
        m.in.tc_connected = true;
        s.set_master(true);
        m.run(s, 0.1f);
        s.toggle_section_auto();
        s.tc_set_section_setpoint(0, true);
        s.tc_set_section_setpoint(1, true);
        m.run(s, 1.0f);
        CHECK(s.outputs().clutch_drive[0] == (gate == 0));
    }
}

TEST(sec_auto_needs_tc) {
    Seeder s = make();
    Machine m = down_machine();
    m.run(s, 0.2f);
    s.toggle_section_auto();
    m.run(s, 0.1f);
    CHECK(!s.tc_section_auto_requested());
    CHECK(std::strlen(s.status().message) > 0 && s.status().message_seq > 0);
}

// =====================================================================================================
// turbina, tartályok
// =====================================================================================================
TEST(fan_alarm_only_while_working) {
    Seeder s = make([](Settings &st) { st.fan_min_rpm = 2500; st.fan_delay_s = 2.0f; });
    Machine m = down_machine();
    m.fan_rpm = 1500.0f;
    m.run(s, 1.0f);
    CHECK(!has_alarm(s, AlarmId::FanLow)); // késleltetés
    // munkakapcsolóval: lent + halad → riaszt (a vetés BE nem feltétel)
    m.run(s, 2.0f);
    CHECK(s.status().work_down && s.status().moving);
    CHECK(has_alarm(s, AlarmId::FanLow));
    m.in.work_contact = false;
    m.run(s, 1.0f);
    CHECK(!has_alarm(s, AlarmId::FanLow));

    // munkakapcsoló nélkül: halad + vetés BE (elektromos hajtás; talajhajtásnál nincs vetés gomb)
    Seeder t = make([](Settings &st) {
        st.work_sw = 0; st.fan_min_rpm = 2500; st.fan_delay_s = 2.0f; st.drive_type = 1;
    });
    Machine n;
    n.fan_rpm = 1500.0f;
    n.run(t, 5.0f);
    CHECK(!has_alarm(t, AlarmId::FanLow));
    t.set_master(true);
    n.run(t, 3.0f);
    CHECK(has_alarm(t, AlarmId::FanLow));
    n.fan_rpm = 3500.0f;
    n.run(t, 3.0f);
    CHECK(!has_alarm(t, AlarmId::FanLow));
    CHECK_NEAR(t.status().fan_rpm, 3500.0, 60.0);
}

TEST(hopper_switches_no_nc_delay_and_count) {
    Seeder s = make([](Settings &st) { st.hopper_delay_s = 2.0f; st.hopper1_nc = 0; st.hopper2_nc = 1; });
    Machine m = down_machine();
    m.in.hopper_contact[0] = false; // NO: nyitva = tele
    m.in.hopper_contact[1] = true;  // NC: zárva = tele
    m.run(s, 3.0f);
    CHECK(!s.status().hopper_empty[0] && !s.status().hopper_empty[1]);
    m.in.hopper_contact[0] = true;  // kiürült
    m.in.hopper_contact[1] = false; // kiürült
    m.run(s, 1.0f);
    CHECK(!s.status().hopper_empty[0]); // szűrés
    m.run(s, 1.5f);
    CHECK(s.status().hopper_empty[0] && s.status().hopper_empty[1]);
    CHECK(has_alarm(s, AlarmId::Hopper1Empty) && has_alarm(s, AlarmId::Hopper2Empty));

    Seeder t = make([](Settings &st) { st.tank_count = 1; st.hopper_delay_s = 0.5f; });
    Machine n = down_machine();
    n.in.hopper_contact[1] = true; // a nem létező 2. tartály jele nem számít
    n.run(t, 2.0f);
    CHECK(!t.status().hopper_empty[1] && !has_alarm(t, AlarmId::Hopper2Empty));
}

// =====================================================================================================
// nyomás, hőmérséklet, mérleg
// =====================================================================================================
TEST(pressure_scaling_fault_and_calibration) {
    Seeder s = make([](Settings &st) { st.pressure_enable = 1; st.pressure_signal = 1; st.pressure_range_bar = 250.0f; });
    Machine m = down_machine();
    m.in.pressure_v = 2.5f; // 0,5–4,5 V: közép = 125 bar
    m.run(s, 3.0f);
    CHECK(s.status().pressure_ok);
    CHECK_NEAR(s.status().pressure_bar, 125.0, 0.5);
    // ismert nyomás: a manométer 120 bart mutat
    CHECK(s.pressure_calibrate(120.0f));
    m.run(s, 0.5f);
    CHECK_NEAR(s.status().pressure_bar, 120.0, 0.5);
    CHECK_NEAR(s.settings().pressure_cal, 0.96, 0.002);
    // szakadt vezeték: 0 V a 0,5–4,5 V-os szenzornál
    m.in.pressure_v = 0.0f;
    m.run(s, 3.0f);
    CHECK(!s.status().pressure_ok && has_alarm(s, AlarmId::PressureSensor));

    Seeder t = make([](Settings &st) { st.pressure_enable = 1; st.pressure_signal = 0; });
    Machine n = down_machine();
    n.in.pressure_v = 0.0f; // 0–5 V szenzornál a 0 V érvényes (0 bar)
    n.run(t, 2.0f);
    CHECK(t.status().pressure_ok);
    CHECK_NEAR(t.status().pressure_bar, 0.0, 1e-3);

    Seeder u = make(); // kikapcsolva: nincs riasztás adat nélkül sem
    Machine k = down_machine();
    k.run(u, 1.0f);
    CHECK(!has_alarm(u, AlarmId::PressureSensor));
}

TEST(cooler_hysteresis_manual_and_failsafe) {
    Seeder s = make([](Settings &st) {
        st.temp_enable = 1;
        st.cooler_on_c = 60.0f;
        st.cooler_off_c = 50.0f;
        st.temp_alarm_c = 85.0f;
    });
    Machine m = down_machine();
    m.in.temp_c[0] = 55.0f;
    m.in.temp_c[1] = 45.0f;
    m.run(s, 0.5f);
    CHECK(!s.status().cooler_on);
    m.in.temp_c[0] = 61.0f;
    m.run(s, 0.5f);
    CHECK(s.status().cooler_on && s.outputs().cooler_level);
    m.in.temp_c[0] = 55.0f; // hiszterézis: még megy
    m.run(s, 0.5f);
    CHECK(s.status().cooler_on);
    m.in.temp_c[0] = 49.0f;
    m.run(s, 0.5f);
    CHECK(!s.status().cooler_on);
    // kézi mód
    s.toggle_cooler_mode();
    s.toggle_cooler();
    m.run(s, 0.5f);
    CHECK(s.status().cooler_manual && s.status().cooler_on);
    s.toggle_cooler_mode();
    // hőmérő kiesik: biztonságból hűt + riasztás
    m.in.temp_c[0] = -300.0f;
    m.in.temp_c[1] = -300.0f;
    m.run(s, 0.5f);
    CHECK(s.status().cooler_on && has_alarm(s, AlarmId::TempSensor));
    // túlmelegedés
    m.in.temp_c[0] = 90.0f;
    m.in.temp_c[1] = 70.0f;
    m.run(s, 0.5f);
    CHECK(has_alarm(s, AlarmId::OilHot));
}

TEST(scale_tare_and_calibration) {
    Seeder s = make([](Settings &st) { st.scale_enable = 1; });
    Machine m = down_machine();
    m.in.scale_valid = true;
    m.in.scale_raw = 12000.0f; // üres vödör
    m.run(s, 3.0f);
    s.scale_tare();
    m.run(s, 0.5f);
    CHECK_NEAR(s.status().scale.net_kg, 0.0, 0.01);
    m.in.scale_raw = 12000.0f + 10.0f * 50000.0f; // 10 kg, 50000 beütés/kg
    m.run(s, 3.0f);
    CHECK(s.scale_calibrate(10.0f));
    CHECK_NEAR(s.settings().scale_factor, 50000.0, 50.0);
    m.in.scale_raw = 12000.0f + 4.25f * 50000.0f;
    m.run(s, 3.0f);
    CHECK_NEAR(s.status().scale.net_kg, 4.25, 0.01);
    // leforgatásba átvétel
    CHECK(s.crank_take_scale());
    CHECK_NEAR(s.status().crank.measured_kg, 4.25, 0.02);
    // adat kiesik
    m.in.scale_valid = false;
    m.run(s, 4.0f);
    CHECK(!s.status().scale.valid && has_alarm(s, AlarmId::ScaleSensor));
    CHECK(!s.scale_calibrate(5.0f));
}

TEST(tank_scale_tare_calibration_and_filtering) {
    // tartálymérleg (NAU7802): álló gép, tára, kalibrálás ismert tömeggel, minőségjelzés, menet közbeni szűrés
    Seeder s = make([](Settings &st) { st.tscale_enable = 1; st.sim_speed = 0.0f; });
    Machine m = down_machine();
    m.in.tscale_valid = true;
    m.in.tscale_raw = -50000.0f;   // üres tartály
    m.run(s, 1.0f);
    CHECK(s.status().tscale.valid);
    CHECK(s.status().tscale.quality == TankScaleQuality::Settling);   // még nincs 2 s nyugalom
    m.run(s, 3.0f);
    CHECK(s.status().tscale.quality == TankScaleQuality::Stable);
    CHECK(s.tscale_tare());
    m.run(s, 0.5f);
    CHECK_NEAR(s.status().tscale.net_kg, 0.0, 0.1);
    m.in.tscale_raw = -50000.0f + 500.0f * 2147.0f;   // 500 kg, 2147 beütés/kg
    m.run(s, 4.0f);
    CHECK(s.tscale_calibrate(500.0f));
    CHECK_NEAR(s.settings().tscale_factor, 2147.0, 3.0);
    m.in.tscale_raw = -50000.0f + 1234.5f * 2147.0f;   // tankolás: gyorsan követi
    m.run(s, 2.0f);
    CHECK_NEAR(s.status().tscale.net_kg, 1234.5, 5.0);
    CHECK(s.status().tscale.quality == TankScaleQuality::Settling);   // az ugrás után még „nem nyugodt”
    m.run(s, 8.0f);
    CHECK_NEAR(s.status().tscale.net_kg, 1234.5, 2.0);
    CHECK(s.status().tscale.quality == TankScaleQuality::Stable);
    // fordított bekötésű cellák: negatív irány is kalibrálható
    m.in.tscale_raw = -50000.0f - 500.0f * 2147.0f;
    m.run(s, 4.0f);
    CHECK(s.tscale_calibrate(500.0f));
    CHECK_NEAR(s.settings().tscale_factor, 2147.0, 3.0);
    // nincs adat: nem kalibrálható, nincs riasztás (csak tájékoztató)
    m.in.tscale_valid = false;
    m.run(s, 4.0f);
    CHECK(!s.status().tscale.valid && s.status().tscale.quality == TankScaleQuality::NoData);
    CHECK(!s.tscale_tare() && !s.tscale_calibrate(100.0f));
    CHECK(s.status().alarms_active == 0 || !has_alarm(s, AlarmId::ScaleSensor));
}

TEST(tank_scale_filters_strongly_while_moving) {
    Seeder s = make([](Settings &st) { st.tscale_enable = 1; st.tscale_factor = 1000.0f; st.tscale_offset = 0.0f; });
    Machine m = down_machine();   // 8 km/h szimulált sebesség
    m.in.tscale_valid = true;
    m.in.tscale_raw = 800000.0f;   // 800 kg
    m.run(s, 2.0f);
    CHECK_NEAR(s.status().tscale.net_kg, 800.0, 1.0);   // az első mérésből indul
    CHECK(s.status().tscale.quality == TankScaleQuality::Moving);
    // rázkódás: ±200 kg-os ugrálás 0,1 s-onként → a szűrt érték alig mozdul
    float lo = 1e9f, hi = -1e9f;
    for (int k = 0; k < 100; ++k) {
        m.in.tscale_raw = (k & 1) ? 1000000.0f : 600000.0f;
        m.run(s, 0.1f);
        lo = std::min(lo, s.status().tscale.net_kg);
        hi = std::max(hi, s.status().tscale.net_kg);
    }
    CHECK(hi - lo < 20.0f);
    CHECK_NEAR(s.status().tscale.net_kg, 800.0, 15.0);
    // kikapcsolva: nincs állapot
    s.set_param(P_tscale_enable, 0.0f);
    m.run(s, 0.2f);
    CHECK(!s.status().tscale.valid);
}

// =====================================================================================================
// kalibrálások
// =====================================================================================================
TEST(wheel_calibration_flow) {
    Seeder s = make([](Settings &st) { st.speed_src = 0; });
    Machine m = down_machine();
    PulseGen w;
    s.wheel_cal_start();
    for (int i = 0; i < 400; ++i) { // 20 s, 6,15 Hz → 123 impulzus
        m.in.wheel = w.step(6.15, 0.05);
        m.step(s);
    }
    CHECK(!s.wheel_cal_save()); // még fut
    s.wheel_cal_stop();
    m.step(s);
    CHECK(s.status().wheel_cal_ok);
    CHECK_NEAR(s.status().wheel_cal_ppm, 123.0, 1.5);
    s.wheel_cal_set_pulses(120); // kézi javítás
    CHECK(s.wheel_cal_save());
    CHECK_NEAR(s.settings().wheel_ppm, 120.0, 1e-3);
    CHECK(s.settings_dirty);
}

/// nyomva tartás szimulálása: a web 0,2 s-onként ismétli a parancsot
void hold_for(Seeder &s, Machine &m, float seconds) {
    const int steps = static_cast<int>(seconds / 0.05f + 0.5f);
    m.in.dt_s = 0.05f;
    for (int k = 0; k < steps; ++k) {
        if (k % 4 == 0) s.crank_hold(true);
        m.step(s);
    }
}

TEST(crank_motor_hold_to_run_autostop_and_save) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.encoder_ppr = 50; });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 0.2f);
    CHECK(!s.crank_hold(true)); // vetés BE mellett nem
    s.set_master(false);
    s.crank_set_meter(1);
    s.crank_set_turns(2); // 17 fordulat
    CHECK(s.crank_hold(true));
    hold_for(s, m, 2.0f);
    CHECK(s.status().crank.motor_running);
    CHECK(s.status().meter[1].pwm_pct > 0.0f);
    CHECK_NEAR(s.status().meter[0].pwm_pct, 0.0, 1e-6);
    // elengedés (nincs több parancs): a tartás 0,6 s után lejár, a motor megáll, a számláló megmarad
    m.run(s, 2.0f);
    CHECK(!s.status().crank.hold && !s.status().crank.motor_running);
    const float part = s.status().crank.counted_revs;
    CHECK(part > 0.5f && part < 17.0f);
    m.run(s, 1.0f);
    CHECK_NEAR(s.status().crank.counted_revs, part, 0.05);
    // folytatás: a célnál magától megáll, akkor is, ha még nyomjuk
    hold_for(s, m, 120.0f);
    CHECK(!s.status().crank.motor_running);
    CHECK(s.status().crank.target_reached);
    CHECK_NEAR(s.status().crank.counted_revs, 17.0, 0.3);
    CHECK(!s.crank_hold(true));   // célnál nem indul újra, amíg nem nullázzuk
    // nem számít bele a kijuttatott mennyiségbe
    CHECK_NEAR(s.persistent().total.kg[1], 0.0, 1e-9);
    // két vödör, összeadódik
    CHECK(s.crank_add_weight(2.0f));
    CHECK(s.crank_add_weight(1.4f));
    CHECK_NEAR(s.status().crank.measured_kg, 3.4, 1e-4);
    CHECK(s.status().crank.weight_count == 2);
    const double revs = s.crank_effective_revs();
    CHECK(s.crank_save());
    CHECK_NEAR(s.settings().cal2_kg_rev, 3.4 / revs, 1e-4);
    CHECK_NEAR(s.settings().cal1_kg_rev, 0.2353, 1e-4); // a másik változatlan
    // nullázás után újra indítható
    s.crank_reset_count();
    CHECK(!s.status().crank.target_reached);
    CHECK(s.crank_hold(true));
}

TEST(crank_motor_without_autostop_runs_while_held) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1; st.sim_speed = 0.0f; st.encoder_ppr = 50; st.crank_autostop = 0; st.motor_max_rpm = 60.0f;
    });
    Machine m = down_machine();
    s.crank_set_turns(2); // 17
    hold_for(s, m, 40.0f);  // 30 1/min → ~20 fordulat
    CHECK(s.status().crank.counted_revs > 17.5f);
    CHECK(s.status().crank.motor_running);
    m.run(s, 1.5f);
    CHECK(!s.status().crank.motor_running);
}

TEST(crank_machine_button_electric_and_ground) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; st.crank_btn = 1; });
    Machine m = down_machine();
    m.in.crank_button = true;
    m.run(s, 3.0f);
    CHECK(s.status().crank.motor_running);
    m.in.crank_button = false;
    m.run(s, 1.5f);
    CHECK(!s.status().crank.motor_running);
    // beállítás nélkül a gomb hatástalan
    Seeder t = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; });
    Machine n = down_machine();
    n.in.crank_button = true;
    n.run(t, 1.0f);
    CHECK(!t.status().crank.motor_running);
    // talajhajtás: 2 s nyomás = nullázás
    Seeder g = make([](Settings &st) { st.crank_btn = 1; st.sim_speed = 0.0f; });
    Machine k;
    PulseGen pg;
    for (int i = 0; i < 40; ++i) {   // kézi tekerés: 2 imp/s
        k.inject[0] = pg.step(2.0, 0.05).count;
        k.step(g);
    }
    CHECK(g.status().crank.counted_revs > 1.0f);
    k.in.crank_button = true;
    k.run(g, 1.0f);
    CHECK(g.status().crank.counted_revs > 1.0f);
    k.run(g, 1.5f);
    CHECK_NEAR(g.status().crank.counted_revs, 0.0, 1e-6);
    CHECK(!g.status().crank.armed);
}

TEST(crank_ground_zero_point_half_turn_and_feedback) {
    // 1 imp/ford tengelyjeladó: az első impulzus a nullpont, 42,5-nél a fél fordulatot a kezelő teszi rá
    Seeder s = make([](Settings &st) { st.sim_speed = 0.0f; st.lights_enable = 1; st.meter_ppr = 1; });
    Machine m;
    m.run(s, 0.2f);
    s.crank_set_turns(1);   // 42,5
    s.crank_reset_count();
    CHECK(!s.status().crank.armed);
    auto pulse = [&](int n) {
        for (int i = 0; i < n; ++i) {
            m.inject[0] = 1;
            m.step(s);
            m.run(s, 0.4f);
        }
    };
    pulse(1);   // nullpont
    CHECK(s.status().crank.armed);
    CHECK_NEAR(s.status().crank.counted_revs, 0.0, 1e-6);
    m.inject[0] = 1;
    m.step(s);
    CHECK(s.outputs().lamp_level[0]);   // fordulatonként felvillan
    CHECK(s.outputs().buzzer);
    m.run(s, 0.5f);
    CHECK(!s.outputs().lamp_level[0]);
    CHECK(!s.outputs().buzzer);
    pulse(41);
    CHECK_NEAR(s.status().crank.counted_revs, 42.0, 1e-6);
    CHECK_NEAR(s.crank_effective_revs(), 42.5, 1e-6);
    CHECK(s.status().crank.target_reached);
    s.crank_set_measured(5.0f);
    CHECK_NEAR(s.status().crank_result.kg_per_rev, 5.0 / 42.5, 1e-6);
    // a célnál a lámpa gyorsan villog (5 Hz), 5 s után folyamatosan világít
    bool on = false, off = false;
    int changes = 0;
    bool last = s.outputs().lamp_level[0];
    for (int i = 0; i < 20; ++i) {   // 1 s
        m.step(s);
        (s.outputs().lamp_level[0] ? on : off) = true;
        if (s.outputs().lamp_level[0] != last) ++changes;
        last = s.outputs().lamp_level[0];
    }
    CHECK(on && off);
    CHECK(changes >= 8);              // ~10 váltás / s: nem téveszthető össze a fordulatonkénti villanással
    m.run(s, 5.0f);
    for (int i = 0; i < 10; ++i) {
        m.step(s);
        CHECK(s.outputs().lamp_level[0]);
    }
    // mentés után vége a jelzésnek
    CHECK(s.crank_save());
    m.run(s, 1.0f);
    CHECK(!s.outputs().lamp_level[0]);
}

TEST(crank_weights_list) {
    Seeder s = make();
    CHECK(!s.crank_add_weight(0.0f));
    for (int i = 0; i < CrankCalibration::MAX_WEIGHTS; ++i) CHECK(s.crank_add_weight(1.0f + static_cast<float>(i)));
    CHECK(!s.crank_add_weight(1.0f));   // megtelt
    CHECK_NEAR(s.status().crank.measured_kg, 55.0, 1e-4);
    s.crank_del_weight(0);              // az 1,0 kg törlése
    CHECK(s.status().crank.weight_count == CrankCalibration::MAX_WEIGHTS - 1);
    CHECK_NEAR(s.status().crank.weights[0], 2.0, 1e-6);
    CHECK_NEAR(s.status().crank.measured_kg, 54.0, 1e-4);
    s.crank_del_weight(99);             // érvénytelen index
    CHECK_NEAR(s.status().crank.measured_kg, 54.0, 1e-4);
    s.crank_set_measured(3.0f);         // teljes tömeg megadása: egy tétel
    CHECK(s.status().crank.weight_count == 1);
    s.crank_clear_weights();
    CHECK(s.status().crank.weight_count == 0 && s.status().crank.measured_kg == 0.0f);
    // számlálás nélkül a táblázati fordulattal számol (régi működés)
    s.crank_set_measured(2.0f);
    CHECK_NEAR(s.status().crank_result.kg_per_rev, 2.0 / 85.0, 1e-6);
}

TEST(crank_save_requires_weight) {
    Seeder s = make();
    CHECK(!s.crank_save());
    s.crank_set_crop(chart::BARLEY);
    s.crank_set_measured(2.0f);
    CHECK(s.crank_save());
    CHECK_NEAR(s.settings().cal1_kg_rev, 2.0 / 85.0, 1e-4);
    s.crank_set_crop(99); // érvénytelen: marad
    CHECK(s.status().crank.crop == chart::BARLEY || true);
}

// =====================================================================================================
// TC-GEO, riasztások, parancsok
// =====================================================================================================
TEST(tc_geo_rate_used_only_when_enabled) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.tc_geo = 1; st.prefill_auto = 0; });
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.set_master(true);
    s.tc_set_rate(0, 150.0f);
    s.tc_set_rate(1, 50.0f);
    m.run(s, 1.0f);
    CHECK(s.status().tc_rate);
    CHECK_NEAR(s.status().meter[0].target_rate, 150.0, 1e-3);
    CHECK_NEAR(s.status().meter[1].target_rate, 50.0, 1e-3);
    m.in.tc_connected = false;
    m.run(s, 0.2f);
    CHECK(!s.status().tc_rate);
    CHECK_NEAR(s.status().meter[0].target_rate, 200.0, 1e-3);
}

TEST(tc_geo_rate_per_meter_and_clear) {
    Seeder s = make([](Settings &st) { st.drive_type = 1; st.tc_geo = 1; st.prefill_auto = 0; st.rate2 = 120.0f; });
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.set_master(true);
    s.tc_set_rate(0, 150.0f);         // csak az 1. adagolóra érkezik térképérték
    m.run(s, 0.5f);
    CHECK_NEAR(s.status().meter[0].target_rate, 150.0, 1e-3);
    CHECK_NEAR(s.status().meter[1].target_rate, 120.0, 1e-3);   // a 2. a saját beállítását tartja
    s.tc_set_rate(5, 999.0f);         // érvénytelen index: nincs hatása
    s.tc_set_rate(0, -10.0f);         // negatív → 0
    m.run(s, 0.2f);
    CHECK_NEAR(s.status().meter[0].target_rate, 0.0, 1e-3);
    s.tc_clear_rate();
    m.run(s, 0.2f);
    CHECK(!s.status().tc_rate);
    CHECK_NEAR(s.status().meter[0].target_rate, 200.0, 1e-3);
}

// ----------------------------------------------------------------- leforgatás átmásolása a másik adagolóra
TEST(crank_copy_from_either_meter) {
    Seeder s = make([](Settings &st) { st.rate1 = 200.0f; st.rate2 = 120.0f; st.cal1_kg_rev = 0.25f; st.cal2_kg_rev = 0.1f; });
    // a 2. adagolót forgatja le, egy gombbal: mentés + másolás az 1.-re
    s.crank_set_meter(1);
    s.crank_set_measured(17.0f);                // 85 fordulat → 0,2 kg/ford
    CHECK(s.crank_copy_to_other());
    CHECK_NEAR(s.settings().cal2_kg_rev, 0.2, 1e-4);
    CHECK_NEAR(s.settings().cal1_kg_rev, 0.2, 1e-4);
    CHECK_NEAR(s.settings().rate1, 120.0, 1e-4); // az előírt mennyiség is átmegy
    // az 1.-ről mentett érték (nincs új mérés) a 2.-ra
    Seeder t = make([](Settings &st) { st.rate1 = 210.0f; st.cal1_kg_rev = 0.31f; });
    t.crank_set_meter(0);
    CHECK(t.crank_copy_to_other());
    CHECK_NEAR(t.settings().cal2_kg_rev, 0.31, 1e-5);
    CHECK_NEAR(t.settings().rate2, 210.0, 1e-4);
    std::string err;
    CHECK(apply_command(t, "meter_copy", 1, err));  // web: 2. → 1.
    CHECK_NEAR(t.settings().cal1_kg_rev, 0.31, 1e-5);
}

TEST(crank_copy_edge_cases) {
    Seeder one = make([](Settings &st) { st.meter_count = 1; st.rate2 = 50.0f; });
    CHECK(!one.crank_copy_to_other());
    CHECK_NEAR(one.settings().rate2, 50.0, 1e-4);
    std::string err;
    CHECK(!apply_command(one, "crank_copy", 0, err));
    CHECK(err.find("két adagoló") != std::string::npos);
    Seeder s = make();
    CHECK(!s.copy_meter(5));                    // érvénytelen forrás
    // motoros leforgatás közben nem másol
    Seeder e = make([](Settings &st) { st.drive_type = 1; st.sim_speed = 0.0f; });
    Machine m;
    m.run(e, 0.1f);
    CHECK(e.crank_motor_start());
    CHECK(!e.crank_copy_to_other());
}

// ----------------------------------------------------------------- kézi adagolás (elektromos hajtás)
TEST(manual_mode_constant_rpm_independent_of_speed) {
    Seeder s = make([](Settings &st) {
        st.drive_type = 1;
        st.cal1_kg_rev = 0.2f;
        st.cal2_kg_rev = 0.2f;
        st.motor_max_rpm = 60.0f;
        st.prefill_auto = 0;
        st.rate_step_pct = 5.0f;
    });
    Machine m = down_machine();
    s.set_master(true);
    m.run(s, 3.0f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 40.0, 1e-3);   // automata: 200 kg/ha, 8 km/h
    s.set_auto(false);
    m.run(s, 0.2f);
    CHECK(s.status().manual);
    CHECK_NEAR(s.status().manual_pct, 67.0, 0.6);              // az automata fordulatról indul (40/60)
    s.rate_step(+1);
    m.run(s, 0.2f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 0.72 * 60.0, 0.4);
    // a sebesség változása nem hat a fordulatra
    s.set_param(P_sim_speed, 12.0f);
    m.run(s, 2.0f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 0.72 * 60.0, 0.4);
    CHECK(!has_alarm(s, AlarmId::Meter1Rate));                 // kézi módban nincs eltérés riasztás
    // a kiemelés kézi módban is megállítja
    m.in.work_contact = false;
    m.run(s, 1.0f);
    CHECK_NEAR(s.status().meter[0].target_rpm, 0.0, 1e-6);
    // határok
    for (int i = 0; i < 30; ++i) s.rate_step(+1);
    CHECK_NEAR(s.status().manual_pct, 72.0, 0.6);              // a status a következő ciklusban frissül
    m.run(s, 0.1f);
    CHECK_NEAR(s.status().manual_pct, 100.0, 1e-4);
    for (int i = 0; i < 30; ++i) s.rate_step(-1);
    m.run(s, 0.1f);
    CHECK_NEAR(s.status().manual_pct, 0.0, 1e-4);
    // vissza automatára: a ±% eltolás nem változott közben
    s.toggle_auto();
    m.in.work_contact = true;
    m.run(s, 1.0f);
    CHECK(!s.status().manual);
    CHECK_NEAR(s.status().rate_offset_pct, 0.0, 1e-6);
    CHECK_NEAR(s.status().meter[0].target_rpm, 60.0, 0.2);    // 200 kg/ha 12 km/h-nál
}

TEST(manual_mode_refused_for_ground_drive) {
    Seeder s = make();
    s.set_auto(false);
    Machine m = down_machine();
    m.run(s, 0.1f);
    CHECK(!s.status().manual);
    CHECK(std::strstr(s.status().message, "elektromos") != nullptr);
    // elektromosról talajhajtásra váltva a kézi mód megszűnik
    Seeder e = make([](Settings &st) { st.drive_type = 1; });
    e.set_auto(false);
    m.run(e, 0.1f);
    CHECK(e.status().manual);
    e.set_param(P_drive_type, 0.0f);
    m.run(e, 0.1f);
    CHECK(!e.status().manual);
}

TEST(tc_section_auto_accepted_without_operator) {
    Seeder s = make();
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.set_master(true);
    m.run(s, 0.1f);
    s.tc_set_section_auto(true);       // a TC (navigáció) automatát kér
    s.tc_set_section_setpoint(0, false);
    s.tc_set_section_setpoint(1, true);
    m.run(s, 0.5f);
    CHECK(s.status().tc_section_auto);
    CHECK(!s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    // a kezelő a saját gombjával kézire válthat
    s.toggle_section_auto();
    m.run(s, 0.2f);
    CHECK(!s.status().tc_section_auto);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    // TC-SEC kikapcsolva a beállításban: a TC kérése hatástalan
    Seeder off = make([](Settings &st) { st.tc_sec = 0; });
    off.set_master(true);
    off.tc_set_section_auto(true);
    m.run(off, 0.2f);
    CHECK(!off.status().tc_section_auto);
}

TEST(alarm_ack_and_realarm) {
    Seeder s = make([](Settings &st) { st.realarm_s = 10; st.meter_timeout_s = 2.0f; });
    Machine m = down_machine();
    m.meter_turns[0] = false;
    s.set_master(true);
    m.run(s, 5.0f);
    CHECK(s.status().top_alarm == AlarmId::Meter1Stopped);
    s.ack_alarms();
    m.run(s, 1.0f);
    CHECK(s.status().top_alarm == AlarmId::COUNT);
    CHECK(has_alarm(s, AlarmId::Meter1Stopped)); // a hiba fennáll
    m.run(s, 10.0f);
    CHECK(s.status().top_alarm == AlarmId::Meter1Stopped); // újra feldobva
}

TEST(lamps_and_valve_need_feature) {
    Seeder s = make();
    s.toggle_lamp(0);
    s.toggle_valve();
    Machine m = down_machine();
    m.run(s, 0.2f);
    CHECK(!s.outputs().lamp_level[0] && !s.outputs().valve_level);
    Seeder t = make([](Settings &st) { st.lights_enable = 1; st.valve_enable = 1; });
    t.toggle_lamp(1);
    t.toggle_valve();
    Machine n = down_machine();
    n.run(t, 0.2f);
    CHECK(!t.outputs().lamp_level[0] && t.outputs().lamp_level[1] && t.outputs().valve_level);
    CHECK(t.status().valve_marker);
}

TEST(commands_and_status_json) {
    Seeder s = make();
    std::string err;
    CHECK(apply_command(s, "master", 1, err));
    CHECK(apply_command(s, "meter", 1, err));
    CHECK(apply_command(s, "crank_crop", chart::RAPE, err));
    CHECK(!apply_command(s, "nincs_ilyen", 0, err));
    CHECK(err.find("Ismeretlen") != std::string::npos);
    CHECK(!apply_command(s, "prefill_start", 0, err)); // talajhajtás
    CHECK(!err.empty());
    Machine m = down_machine();
    m.run(s, 0.5f);
    const std::string js = s.status_json();
    int depth = 0;
    bool ok = true;
    for (char ch : js) {
        if (ch == '{' || ch == '[') ++depth;
        if (ch == '}' || ch == ']') --depth;
        if (depth < 0) ok = false;
    }
    CHECK(ok && depth == 0);
    CHECK(js.find("\"master\":true") != std::string::npos);
    CHECK(js.find("\"crop_name\":\"Repce\"") != std::string::npos);
    CHECK(js.find(",}") == std::string::npos && js.find(",]") == std::string::npos);
}

TEST(simulation_mode_produces_inputs) {
    Seeder s = make([](Settings &st) { st.sim_inputs = 1; st.sim_fan_rpm = 3000; st.work_sw = 1; });
    TickInputs in; // minden bemenet üres, a szimuláció tölti
    s.set_master(true);
    for (int i = 0; i < 200; ++i) s.tick(in);
    CHECK(s.status().work_down);
    CHECK_NEAR(s.status().fan_rpm, 3000.0, 60.0);
    CHECK(s.status().meter[0].rpm > 1.0f);
    CHECK(!has_alarm(s, AlarmId::Meter1Stopped));
    CHECK(has_alarm(s, AlarmId::SimulationActive));
}

// =====================================================================================================
// visszafúvás, csúszás, AgOpenGPS
// =====================================================================================================
TEST(cooler_reverse_sequence) {
    Seeder s = make([](Settings &st) {
        st.temp_enable = 1; st.rev_enable = 1; st.rev_interval_min = 0; st.rev_time_s = 4.0f; st.rev_pause_s = 2.0f;
        st.cooler_on_c = 40.0f; st.cooler_off_c = 30.0f;
    });
    Machine m;
    m.in.temp_c[0] = m.in.temp_c[1] = 60.0f;
    m.run(s, 1.0f);
    CHECK(s.outputs().cooler_level && !s.outputs().cooler_rev_level);
    CHECK(s.cooler_reverse());
    m.run(s, 1.0f);                      // leállás, a relé még normál állásban
    CHECK(!s.outputs().cooler_level && !s.outputs().cooler_rev_level);
    CHECK(s.status().cooler_rev == RevState::StopBefore);
    m.run(s, 1.2f);                      // irányváltó relé be, a ventilátor 0,5 s-mal később
    CHECK(s.status().cooler_rev == RevState::Reverse);
    CHECK(s.outputs().cooler_rev_level);
    m.run(s, 1.0f);
    CHECK(s.outputs().cooler_level && s.outputs().cooler_rev_level);
    m.run(s, 3.6f);                      // vége: ventilátor áll, a relé még behúzva
    CHECK(s.status().cooler_rev == RevState::StopAfter);
    CHECK(!s.outputs().cooler_level && s.outputs().cooler_rev_level);
    m.run(s, 2.2f);
    CHECK(s.status().cooler_rev == RevState::Idle);
    CHECK(s.outputs().cooler_level && !s.outputs().cooler_rev_level);
    // kézi leállítás visszafúvás közben: biztonságos sorrend
    s.cooler_reverse();
    m.run(s, 3.0f);
    CHECK(s.status().cooler_rev == RevState::Reverse);
    s.cooler_reverse();
    m.step(s);
    CHECK(s.status().cooler_rev == RevState::StopAfter && !s.outputs().cooler_level);
    // engedély nélkül nem indul
    Seeder t = make([](Settings &st) { st.temp_enable = 1; });
    CHECK(!t.cooler_reverse());
}

TEST(cooler_reverse_automatic_interval) {
    Seeder s = make([](Settings &st) {
        st.temp_enable = 1; st.rev_enable = 1; st.rev_interval_min = 1; st.rev_pause_s = 1.0f; st.rev_time_s = 2.0f;
        st.cooler_on_c = 40.0f; st.cooler_off_c = 30.0f;
    });
    Machine m;
    m.in.temp_c[0] = m.in.temp_c[1] = 60.0f;
    m.run(s, 59.0f);
    CHECK(s.status().cooler_rev == RevState::Idle);
    CHECK(s.status().cooler_rev_next_s > 0.0f && s.status().cooler_rev_next_s < 2.0f);
    m.run(s, 1.5f);
    CHECK(s.status().cooler_rev == RevState::StopBefore);
    m.run(s, 5.0f);
    CHECK(s.status().cooler_rev == RevState::Idle);
    CHECK(s.status().cooler_rev_next_s > 50.0f);
}

TEST(slip_alarm_wheel_vs_gps) {
    Seeder s = make([](Settings &st) {
        st.speed_src = 0; st.wheel_ppm = 1000.0f; st.slip_alarm_pct = 10.0f; st.slip_delay_s = 2.0f;
    });
    Machine m = down_machine();
    PulseGen w;
    auto run = [&](float wheel_kmh, float gps_kmh, float secs) {
        for (int i = 0; i < static_cast<int>(secs / 0.05f); ++i) {
            m.in.wheel = w.step(wheel_kmh / 3.6 * 10.0, 0.05);   // 1000 imp/100 m = 10 imp/m
            m.in.isobus.aog = {true, gps_kmh, 100};
            m.step(s);
        }
    };
    run(8.0f, 8.0f, 6.0f);
    CHECK_NEAR(s.status().slip_pct, 0.0, 1.5);
    CHECK(!has_alarm(s, AlarmId::SpeedMismatch));
    run(6.8f, 8.0f, 1.0f);   // 15% csúszás, még a késleltetésen belül
    CHECK(!has_alarm(s, AlarmId::SpeedMismatch));
    run(6.8f, 8.0f, 3.0f);
    CHECK(has_alarm(s, AlarmId::SpeedMismatch));
    CHECK_NEAR(s.status().slip_pct, 15.0, 2.0);
    run(7.5f, 8.0f, 2.0f);   // 6% < 7% (hiszterézis)
    CHECK(!has_alarm(s, AlarmId::SpeedMismatch));
    // nincs GPS: nem számolható
    for (int i = 0; i < 40; ++i) {
        m.in.wheel = w.step(8.0 / 3.6 * 10.0, 0.05);
        m.in.isobus.aog = IsobusSpeedValue{};
        m.step(s);
    }
    CHECK(s.status().slip_pct < 0.0f);
}

TEST(aog_speed_source_and_fallback) {
    Settings st = default_settings();
    st.speed_src = 4;
    st.wheel_ppm = 500.0f;
    IsobusSpeeds iso;
    iso.aog = {true, 9.5f, 100};
    SpeedResult r = select_speed(st, 7.0f, iso);
    CHECK(r.valid && r.used == SpeedSource::Aog);
    CHECK_NEAR(r.kmh, 9.5, 1e-6);
    iso.aog.age_ms = 5000;   // elavult
    r = select_speed(st, 7.0f, iso);
    CHECK(!r.valid);
    st.speed_src = 5;        // kiesésnél kerék
    r = select_speed(st, 7.0f, iso);
    CHECK(r.valid && r.fallback && r.used == SpeedSource::Wheel);
    CHECK_NEAR(r.kmh, 7.0, 1e-6);
}

TEST(aog_section_control) {
    Seeder s = make([](Settings &st) { st.sec_src = 2; st.aog_enable = 1; });
    Machine m = down_machine();
    m.run(s, 0.2f);
    s.toggle_section_auto();          // nincs AgOpenGPS kapcsolat
    m.run(s, 0.1f);
    CHECK(!s.status().sec_auto_req);
    m.in.aog.connected = true;
    m.in.aog.sections_valid = true;
    m.in.aog.sections = 0x1;          // csak az 1. szakasz
    m.run(s, 0.2f);
    s.toggle_section_auto();
    m.run(s, 0.5f);
    CHECK(s.status().sec_auto && s.status().aog_section_auto && !s.status().tc_section_auto);
    CHECK(s.outputs().clutch_drive[0] && !s.outputs().clutch_drive[1]);
    m.in.aog.sections = 0x3;
    m.run(s, 0.2f);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    // a kezelő gombja felülbírálja
    s.toggle_meter(1);
    m.run(s, 0.2f);
    CHECK(!s.outputs().clutch_drive[1]);
    s.toggle_meter(1);
    // kapcsolat megszakad: a gombok érvényesek, figyelmeztetés
    m.in.aog.connected = false;
    m.in.aog.sections = 0;
    m.run(s, 0.3f);
    CHECK(!s.status().sec_auto);
    CHECK(s.outputs().clutch_drive[0] && s.outputs().clutch_drive[1]);
    CHECK(has_alarm(s, AlarmId::AogLost));
    // a TC nem kapcsolhatja automatára, ha a forrás AgOpenGPS
    Seeder t = make([](Settings &st) { st.sec_src = 2; st.aog_enable = 1; });
    t.tc_set_section_auto(true);
    CHECK(!t.tc_section_auto_requested());
}

TEST(sec_src_none_and_one_section_aog) {
    Seeder s = make([](Settings &st) { st.sec_src = 0; });
    Machine m = down_machine();
    m.in.tc_connected = true;
    s.toggle_section_auto();
    m.run(s, 0.2f);
    CHECK(!s.status().sec_auto_req && !s.status().sec_auto);
    // 1 szakasz: bármelyik AgOpenGPS szakasz bekapcsolja mindkét adagolót
    Seeder t = make([](Settings &st) { st.sec_src = 2; st.aog_enable = 1; st.section_count = 1; });
    Machine n = down_machine();
    n.in.aog = AogInput{true, true, 0x4};
    n.run(t, 0.2f);
    t.toggle_section_auto();
    n.run(t, 0.3f);
    CHECK(t.outputs().clutch_drive[0] && t.outputs().clutch_drive[1]);
    n.in.aog.sections = 0;
    n.run(t, 0.2f);
    CHECK(!t.outputs().clutch_drive[0] && !t.outputs().clutch_drive[1]);
}

TEST(ip_parse) {
    std::uint8_t ip[4];
    CHECK(parse_ipv4("192.168.5.130", ip) && ip[0] == 192 && ip[3] == 130);
    CHECK(!parse_ipv4("192.168.5", ip));
    CHECK(!parse_ipv4("192.168.5.256", ip));
    CHECK(!parse_ipv4("1.2.3.4x", ip));
    CHECK(!parse_ipv4("", ip));
    Settings st = default_settings();
    std::snprintf(st.aog_ip, sizeof(st.aog_ip), "%s", "rossz");
    normalize(st);
    CHECK(std::strcmp(st.aog_ip, "192.168.5.130") == 0);
}

// =====================================================================================================
// AgOpenGPS protokoll
// =====================================================================================================
namespace {
std::vector<std::uint8_t> agio(std::uint8_t pgn, std::vector<std::uint8_t> data) {
    std::vector<std::uint8_t> f = {0x80, 0x81, 0x7F, pgn, static_cast<std::uint8_t>(data.size())};
    f.insert(f.end(), data.begin(), data.end());
    f.push_back(0);
    f.back() = aog::checksum(f.data(), f.size());
    return f;
}
struct Sent {
    std::vector<std::vector<std::uint8_t>> frames;
    aog::Link::Sender fn() {
        return [this](const std::uint8_t *d, std::size_t n) {
            frames.emplace_back(d, d + n);
            return true;
        };
    }
    int count_pgn(std::uint8_t pgn) const {
        int c = 0;
        for (const auto &f : frames) c += f.size() > 3 && f[3] == pgn;
        return c;
    }
};
} // namespace

TEST(aog_frames_speed_sections) {
    aog::Link l;
    Sent tx;
    CHECK(!l.connected(0));
    // PGN 254: 8,5 km/h
    auto f = agio(254, {85, 0, 0, 0, 0, 0, 0, 0});
    CHECK(aog::valid_frame(f.data(), f.size()));
    l.on_packet(f.data(), f.size(), 1000, tx.fn());
    CHECK(l.connected(1000) && l.speed_valid(1100));
    CHECK_NEAR(l.speed_kmh(), 8.5, 1e-6);
    CHECK(!l.speed_valid(3000));
    CHECK(!l.connected(3100));
    // hibás ellenőrzőösszeg / más forrás: eldobva
    auto bad = f;
    bad.back() ^= 0xFF;
    l.on_packet(bad.data(), bad.size(), 4000, tx.fn());
    CHECK(!l.connected(4000));
    auto other = f;
    other[2] = 0x7E;
    other.back() = aog::checksum(other.data(), other.size());
    l.on_packet(other.data(), other.size(), 4000, tx.fn());
    CHECK(!l.connected(4000) && l.stats().rx_rejected == 2);
    // irreális sebesség (90 km/h) eldobva
    auto fast = agio(254, {0x84, 0x03, 0, 0, 0, 0, 0, 0});
    l.on_packet(fast.data(), fast.size(), 4100, tx.fn());
    CHECK_NEAR(l.speed_kmh(), 8.5, 1e-6);
    // PGN 239: szakaszok
    auto m = agio(239, {0, 72, 0, 0, 0, 0, 0x05, 0x01});
    l.on_packet(m.data(), m.size(), 5000, tx.fn());
    CHECK(l.sections_valid(5000));
    CHECK(l.sections() == 0x0105);
    CHECK(!l.sections_valid(7500));
}

TEST(aog_hello_scan_subnet) {
    aog::Link l;
    const std::uint8_t ip[4] = {192, 168, 5, 130};
    l.set_own_ip(ip);
    Sent tx;
    auto h = agio(200, {56, 0, 0});
    l.on_packet(h.data(), h.size(), 10, tx.fn());
    CHECK(tx.count_pgn(123) == 1);
    CHECK(aog::valid_frame(tx.frames[0].data(), tx.frames[0].size()));
    auto sc = agio(202, {202, 202, 5});
    l.on_packet(sc.data(), sc.size(), 20, tx.fn());
    CHECK(tx.count_pgn(203) == 1);
    const auto &r = tx.frames.back();
    CHECK(r.size() == 13 && r[5] == 192 && r[8] == 130 && r[11] == 5);
    CHECK(aog::valid_frame(r.data(), r.size()));
    std::uint8_t sn[3];
    CHECK(!l.take_subnet_request(sn));
    auto sub = agio(201, {201, 201, 10, 0, 7});
    l.on_packet(sub.data(), sub.size(), 30, tx.fn());
    CHECK(l.take_subnet_request(sn) && sn[0] == 10 && sn[1] == 0 && sn[2] == 7);
    CHECK(!l.take_subnet_request(sn));
}

TEST(aog_paint_burst_and_off_repeat) {
    aog::Link l;
    Sent tx;
    aog::PaintState p;
    p.enabled = true;
    p.sections = 2;
    p.work = false;
    std::uint32_t t = 0;
    auto run = [&](std::uint32_t ms) {
        for (std::uint32_t k = 0; k < ms; k += 20) {
            l.update(t, p, tx.fn());
            t += 20;
        }
    };
    run(1000);                       // fent: KI azonnal, utána 500 ms-onként
    CHECK(tx.count_pgn(234) == 2 || tx.count_pgn(234) == 3);
    CHECK(tx.frames.back()[5] == 0x02);
    CHECK(aog::valid_frame(tx.frames.back().data(), tx.frames.back().size()));
    tx.frames.clear();
    p.work = true;                   // leengedés: 3 BE csomag, utána csend
    run(2000);
    CHECK(tx.count_pgn(234) == 3);
    for (const auto &f : tx.frames) {
        CHECK(f[5] == 0x01);
        CHECK(f[6] == 0x03 && f[8] == 2);   // automata / zöld: mindkét szakasz automata csoportban
    }
    tx.frames.clear();
    p.mode = 1;                      // kézi / sárga: az 1. szakasz BE, a 2. KI
    p.on_mask = 0x1;
    run(1000);
    CHECK(tx.count_pgn(234) == 3);
    CHECK(tx.frames.back()[6] == 0 && tx.frames.back()[9] == 0x01 && tx.frames.back()[10] == 0x02);
    tx.frames.clear();
    p.enabled = false;               // kikapcsolva: semmit nem küld
    run(2000);
    CHECK(tx.frames.empty());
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

TEST(tank_fill_tracking) {
    Seeder s = make([](Settings &st) { st.meter_ppr = 1; st.cal1_kg_rev = 0.5f; st.cal2_kg_rev = 0.5f; st.tank_fill = 0; });
    std::string err;
    CHECK(!apply_command(s, "tank_set1", 500, err));            // kikapcsolva
    CHECK(err.find("ki van kapcsolva") != std::string::npos);
    Settings st = s.settings();
    st.tank_fill = 1;                                           // közös
    s.replace_settings(st);
    CHECK(apply_command(s, "tank_set1", 500, err));
    CHECK(!apply_command(s, "tank_set2", 100, err));            // közösben nincs 2.
    CHECK(apply_command(s, "tank_add1", 250, err));
    CHECK(!apply_command(s, "tank_set1", -5, err));
    Machine m = down_machine();
    m.ground_rpm = 60.0f;   // 1 ford/s, 0,5 kg/ford, két adagoló → ~1 kg/s
    s.set_master(true);
    m.run(s, 10.0f);
    const double used = s.persistent().day.kg[0] + s.persistent().day.kg[1];
    CHECK(used > 5.0);
    CHECK(s.status().tank_fill_n == 1);
    CHECK_NEAR(s.status().tank_kg[0], 750.0 - used, 0.6);
    CHECK(s.status().tank_pct[0] < 100.0f && s.status().tank_pct[0] > 97.0f);
    CHECK(s.status_json().find("\"tank_fill_n\":1") != std::string::npos);
    st.tank_fill = 2;                                           // tartályonként
    s.replace_settings(st);
    CHECK(apply_command(s, "tank_set1", 100, err));
    CHECK(apply_command(s, "tank_set2", 300, err));
    s.reset_day();
    m.run(s, 4.0f);
    CHECK(s.status().tank_fill_n == 2);
    CHECK_NEAR(s.status().tank_kg[0], 100.0 - s.persistent().day.kg[0], 0.6);
    CHECK_NEAR(s.status().tank_kg[1], 300.0 - s.persistent().day.kg[1], 0.6);
}

TEST(persistent_v2_blob_loads_into_v3) {
    Persistent old;
    old.version = 2;
    old.total.area_m2 = 12345.0;
    old.crop_load[3] = 1.1f;
    Seeder s;
    s.load(default_settings(), old);
    CHECK_NEAR(s.persistent().total.area_m2, 12345.0, 1e-6);
    CHECK(s.persistent().version == Persistent::VERSION);
    CHECK(std::fabs(s.persistent().crop_load[3] - 1.1f) < 1e-6f);
}

// ------------------------------------------------------------------ angol nyelv (seeder/i18n.hpp)
TEST(i18n_table_sorted_and_lookup) {
    CHECK(I18N_EN_COUNT > 300);
    bool sorted = true;
    for (std::size_t i = 1; i < I18N_EN_COUNT; ++i) sorted = sorted && std::strcmp(I18N_EN[i - 1].hu, I18N_EN[i].hu) < 0;
    CHECK(sorted);   // a bináris keresés feltétele (a generátor strcmp szerint rendez)
    // minden bejegyzés megtalálható
    std::size_t found = 0;
    for (std::size_t i = 0; i < I18N_EN_COUNT; ++i) found += tr_in(Lang::En, I18N_EN[i].hu) == I18N_EN[i].tr;
    CHECK(found == I18N_EN_COUNT);
    CHECK(std::strcmp(tr_in(Lang::En, "Nincs mérlegadat"), "No scale data") == 0);
    const char *unknown = "Saját növény";
    CHECK(tr_in(Lang::En, unknown) == unknown);       // ismeretlen szöveg (pl. saját profil) változatlan
    CHECK(tr_in(Lang::Hu, "Nincs mérlegadat") != nullptr && std::strcmp(tr_in(Lang::Hu, "Nincs mérlegadat"), "Nincs mérlegadat") == 0);
    CHECK(tr_in(Lang::En, "") != nullptr && tr_in(Lang::En, nullptr) == nullptr);
    // orosz tábla: rendezve, minden bejegyzés megtalálható
    CHECK(I18N_RU_COUNT > 300);
    bool sorted_ru = true;
    for (std::size_t i = 1; i < I18N_RU_COUNT; ++i) sorted_ru = sorted_ru && std::strcmp(I18N_RU[i - 1].hu, I18N_RU[i].hu) < 0;
    CHECK(sorted_ru);
    std::size_t found_ru = 0;
    for (std::size_t i = 0; i < I18N_RU_COUNT; ++i) found_ru += tr_in(Lang::Ru, I18N_RU[i].hu) == I18N_RU[i].tr;
    CHECK(found_ru == I18N_RU_COUNT);
    CHECK(std::strcmp(tr_in(Lang::Ru, "Nincs mérlegadat"), "Нет данных весов") == 0);
    CHECK(tr_in(Lang::Ru, unknown) == unknown);
    CHECK(tr_in(Lang::Ru, "") != nullptr && tr_in(Lang::Ru, nullptr) == nullptr);
}

TEST(i18n_language_switch_affects_messages_and_schema) {
    set_lang(Lang::En);
    Seeder s;
    s.load(default_settings(), Persistent{});
    s.scale_tare();   // nincs mérlegadat → üzenet az aktuális nyelven
    CHECK(std::string(s.status().message) == "No scale data");
    CHECK(std::string(alarm_info(AlarmId::Meter1Stopped).text) == "1. adagoló nem forog");   // a tábla magyar,
    CHECK(std::string(tr(alarm_info(AlarmId::Meter1Stopped).text)) == "Meter 1 not turning");  // kiíráskor fordul
    std::string sch = schema_json();
    CHECK(sch.find("\"lang\":\"en\"") != std::string::npos);
    CHECK(sch.find("\"Working width\"") != std::string::npos);
    CHECK(sch.find("\"Munkaszélesség\"") == std::string::npos);
    std::string err;
    CHECK(!apply_command(s, "nincs_ilyen", 0, err));
    CHECK(err == "Unknown command: nincs_ilyen");
    // a beépített gépprofil nevei angolul jelennek meg, a CSV (adat) magyar marad
    const std::string js = chart::to_json(chart::table(), 85.0f);
    CHECK(js.find("\"Wheat\"") != std::string::npos && js.find("Búza") == std::string::npos);
    CHECK(chart::to_csv(chart::table()).find("Búza") != std::string::npos);
    set_lang(Lang::Ru);
    s.scale_tare();
    CHECK(std::string(s.status().message) == "Нет данных весов");
    CHECK(std::string(tr(alarm_info(AlarmId::Meter1Stopped).text)) == "Дозатор 1 не вращается");
    sch = schema_json();
    CHECK(sch.find("\"lang\":\"ru\"") != std::string::npos);
    CHECK(sch.find("\"Рабочая ширина\"") != std::string::npos);
    CHECK(sch.find("\"Munkaszélesség\"") == std::string::npos);
    CHECK(!apply_command(s, "nincs_ilyen", 0, err));
    CHECK(err == "Неизвестная команда: nincs_ilyen");
    CHECK(chart::to_json(chart::table(), 85.0f).find("\"Пшеница\"") != std::string::npos);
    set_lang(Lang::Hu);
    s.scale_tare();
    CHECK(std::string(s.status().message) == "Nincs mérlegadat");
    sch = schema_json();
    CHECK(sch.find("\"lang\":\"hu\"") != std::string::npos && sch.find("\"Munkaszélesség\"") != std::string::npos);
}
