#include "seeder/seeder.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace seeder {
namespace {
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float maxf(float a, float b) { return a > b ? a : b; }

const AlarmInfo ALARMS[] = {
    {"METER1_STOPPED", TRN("1. adagoló nem forog"), Severity::Alarm},
    {"METER2_STOPPED", TRN("2. adagoló nem forog"), Severity::Alarm},
    {"METER1_RATE", TRN("1. adagoló: előírt mennyiség nem tartható"), Severity::Alarm},
    {"METER2_RATE", TRN("2. adagoló: előírt mennyiség nem tartható"), Severity::Alarm},
    {"FAN_LOW", TRN("Turbina fordulat alacsony"), Severity::Alarm},
    {"FAN_HIGH", TRN("Turbina fordulat magas"), Severity::Warning},
    {"HOPPER1_EMPTY", TRN("1. tartály kiürült"), Severity::Alarm},
    {"HOPPER2_EMPTY", TRN("2. tartály kiürült"), Severity::Alarm},
    {"NO_SPEED", TRN("Nincs sebességjel"), Severity::Alarm},
    {"SPEED_FALLBACK", TRN("GPS / ISOBUS sebesség kiesett, kerékjeladó"), Severity::Warning},
    {"OIL_HOT", TRN("Hidraulikaolaj túlmelegedett"), Severity::Alarm},
    {"TEMP_SENSOR", TRN("Olajhőmérő hiba"), Severity::Warning},
    {"PRESSURE_SENSOR", TRN("Nyomásszenzor hiba"), Severity::Warning},
    {"SCALE_SENSOR", TRN("Mérleg (HX711) nem válaszol"), Severity::Warning},
    {"WHEEL_NOT_CAL", TRN("Kerékjeladó nincs kalibrálva"), Severity::Info},
    {"SIMULATION", TRN("Szimuláció aktív"), Severity::Info},
    {"TC_LOST", TRN("Task Controller kapcsolat megszakadt"), Severity::Warning},
    {"SPEED_MISMATCH", TRN("Kerék és GPS sebesség eltér (csúszás)"), Severity::Warning},
    {"AOG_LOST", TRN("AgOpenGPS kapcsolat megszakadt"), Severity::Warning},
    {"METER1_JAM", TRN("1. adagoló beszorult"), Severity::Alarm},
    {"METER2_JAM", TRN("2. adagoló beszorult"), Severity::Alarm},
    {"MOTOR1_FAULT", TRN("1. motor: hiba / nincs CAN kapcsolat"), Severity::Alarm},
    {"MOTOR2_FAULT", TRN("2. motor: hiba / nincs CAN kapcsolat"), Severity::Alarm},
};
static_assert(sizeof(ALARMS) / sizeof(ALARMS[0]) == static_cast<std::size_t>(AlarmId::COUNT), "alarm table");

void append_kv(std::string &o, const char *key, double v, int decimals) {
    char buf[80];
    std::snprintf(buf, sizeof(buf), "\"%s\":%.*f,", key, decimals, std::isfinite(v) ? v : 0.0);
    o += buf;
}
void append_kv(std::string &o, const char *key, bool v) {
    o += '"';
    o += key;
    o += "\":";
    o += v ? "true," : "false,";
}
void append_kv(std::string &o, const char *key, const char *v) {
    o += '"';
    o += key;
    o += "\":\"";
    o += json_escape(v);
    o += "\",";
}
void append_totals(std::string &o, const char *key, const Totals &t) {
    char buf[220];
    std::snprintf(buf, sizeof(buf), "\"%s\":{\"ha\":%.3f,\"km\":%.3f,\"h\":%.2f,\"kg1\":%.1f,\"kg2\":%.1f},", key,
                  t.area_m2 / 10000.0, t.distance_m / 1000.0, t.work_time_s / 3600.0, t.kg[0], t.kg[1]);
    o += buf;
}

/// Impulzusok előállítása egy frekvenciából (szimuláció).
PulseSample make_pulses(float hz, float dt, double &acc, double &since_us) {
    PulseSample p;
    since_us += static_cast<double>(dt) * 1e6;
    if (hz > 0.0f) {
        acc += static_cast<double>(hz) * dt;
        const double whole = std::floor(acc);
        if (whole >= 1.0) {
            p.count = static_cast<std::uint32_t>(whole);
            acc -= whole;
            since_us = acc / hz * 1e6;
        }
        p.last_period_us = static_cast<std::uint32_t>(1e6 / hz > 4e9 ? 4e9 : 1e6 / hz);
    }
    p.us_since_last = since_us > 4e9 ? 0xFFFFFFFFu : static_cast<std::uint32_t>(since_us);
    return p;
}

constexpr AlarmId METER_STOPPED[MAX_METERS] = {AlarmId::Meter1Stopped, AlarmId::Meter2Stopped};
constexpr AlarmId METER_RATE[MAX_METERS] = {AlarmId::Meter1Rate, AlarmId::Meter2Rate};
constexpr AlarmId METER_JAM[MAX_METERS] = {AlarmId::Meter1Jam, AlarmId::Meter2Jam};
constexpr AlarmId MOTOR_FAULT[MAX_METERS] = {AlarmId::Motor1Fault, AlarmId::Motor2Fault};
constexpr AlarmId HOPPER_EMPTY[2] = {AlarmId::Hopper1Empty, AlarmId::Hopper2Empty};
} // namespace

// ------------------------------------------------------------------------- címkék
const char *speed_source_label(SpeedSource s) {
    switch (s) {
    case SpeedSource::Wheel: return tr("Kerékjeladó");
    case SpeedSource::IsobusGround: return tr("ISOBUS föld (radar/GPS)");
    case SpeedSource::IsobusWheel: return tr("ISOBUS traktor kerék");
    case SpeedSource::IsobusMachine: return tr("ISOBUS gép által választott");
    case SpeedSource::Nmea: return "NMEA GPS";
    case SpeedSource::Simulated: return tr("Szimulált");
    case SpeedSource::Aog: return "AgOpenGPS";
    default: return "Nincs";
    }
}

const char *sow_state_label(SowState s) {
    switch (s) {
    case SowState::Off: return tr("Vetés KI");
    case SowState::Raised: return tr("Gép kiemelve");
    case SowState::Standing: return tr("Áll");
    case SowState::Sowing: return tr("Vetés");
    case SowState::Prefill: return tr("Feltöltés");
    case SowState::Alarm: return tr("Riasztás");
    }
    return "";
}

const char *rev_label(RevState s) {
    switch (s) {
    case RevState::StopBefore: return tr("Leállás (irányváltás előtt)");
    case RevState::Reverse: return tr("Visszafúvás");
    case RevState::StopAfter: return tr("Leállás (irányváltás után)");
    default: return tr("Normál");
    }
}

const char *prefill_label(PrefillState s) {
    switch (s) {
    case PrefillState::Filling: return tr("Feltöltés");
    case PrefillState::AfterRun: return tr("START – indulhatsz");
    default: return "Nincs";
    }
}

void pressure_signal_range(int signal, float &v_min, float &v_max) {
    switch (signal) {
    case 1: v_min = 0.5f; v_max = 4.5f; break;
    case 2: v_min = 0.5f; v_max = 5.0f; break;
    case 3: v_min = 0.0f; v_max = 4.5f; break;
    default: v_min = 0.0f; v_max = 5.0f; break;
    }
}

const AlarmInfo &alarm_info(AlarmId id) {
    const auto i = static_cast<std::size_t>(id);
    return ALARMS[i < static_cast<std::size_t>(AlarmId::COUNT) ? i : 0];
}

void Alarms::set(AlarmId id, bool on) {
    const unsigned i = static_cast<unsigned>(id);
    const std::uint32_t bit = 1u << i;
    if (on && !(active_ & bit)) {
        unacked_ |= bit; // felfutó él: új, nyugtázatlan
        acked_for_[i] = 0.0f;
    }
    if (on) active_ |= bit;
    else {
        active_ &= ~bit;
        unacked_ &= ~bit;
    }
}

void Alarms::ack_all() {
    unacked_ = 0;
    for (auto &t : acked_for_) t = 0.0f;
}

void Alarms::tick(float dt, float realarm_s) {
    if (realarm_s <= 0.0f) return;
    for (unsigned i = 0; i < static_cast<unsigned>(AlarmId::COUNT); ++i) {
        const std::uint32_t bit = 1u << i;
        if (!(active_ & bit) || (unacked_ & bit) || ALARMS[i].severity != Severity::Alarm) continue;
        acked_for_[i] += dt;
        if (acked_for_[i] >= realarm_s) {
            unacked_ |= bit;
            acked_for_[i] = 0.0f;
        }
    }
}

AlarmId Alarms::top_unacked_alarm() const {
    const std::uint32_t m = unacked_mask();
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(AlarmId::COUNT); ++i)
        if ((m >> i) & 1u && ALARMS[i].severity == Severity::Alarm) return static_cast<AlarmId>(i);
    return AlarmId::COUNT;
}

// ------------------------------------------------------------------------- sebesség
SpeedResult select_speed(const Settings &s, float wheel_kmh, const IsobusSpeeds &iso) {
    SpeedResult r;
    const std::uint32_t timeout = static_cast<std::uint32_t>(s.speed_timeout_ms);
    auto ok = [timeout](const IsobusSpeedValue &v) { return v.valid && v.age_ms <= timeout; };
    switch (s.speed_src) {
    case 0:
        r.kmh = wheel_kmh;
        r.used = SpeedSource::Wheel;
        r.valid = s.wheel_ppm >= 1.0f;
        return r;
    case 3:
        r.kmh = s.sim_speed;
        r.used = SpeedSource::Simulated;
        r.valid = true;
        return r;
    case 4:
    case 5:
        if (ok(iso.aog)) {
            r.kmh = iso.aog.kmh < 0.0f ? 0.0f : iso.aog.kmh;
            r.used = SpeedSource::Aog;
            r.valid = true;
        } else if (s.speed_src == 5) {
            r.kmh = wheel_kmh;
            r.used = SpeedSource::Wheel;
            r.valid = s.wheel_ppm >= 1.0f;
            r.fallback = true;
        }
        return r;
    default: break;
    }
    struct Cand {
        const IsobusSpeedValue *v;
        SpeedSource src;
    };
    Cand order[4];
    int n = 0;
    switch (s.isobus_speed_pref) {
    case 1: order[n++] = {&iso.ground, SpeedSource::IsobusGround}; break;
    case 2: order[n++] = {&iso.wheel, SpeedSource::IsobusWheel}; break;
    case 3: order[n++] = {&iso.machine, SpeedSource::IsobusMachine}; break;
    case 4: order[n++] = {&iso.nmea, SpeedSource::Nmea}; break;
    default:
        order[n++] = {&iso.machine, SpeedSource::IsobusMachine};
        order[n++] = {&iso.ground, SpeedSource::IsobusGround};
        order[n++] = {&iso.nmea, SpeedSource::Nmea};
        order[n++] = {&iso.wheel, SpeedSource::IsobusWheel};
        break;
    }
    for (int i = 0; i < n; ++i) {
        if (ok(*order[i].v)) {
            r.kmh = order[i].v->kmh < 0.0f ? 0.0f : order[i].v->kmh;
            r.used = order[i].src;
            r.valid = true;
            return r;
        }
    }
    if (s.speed_src == 2) {
        r.kmh = wheel_kmh;
        r.used = SpeedSource::Wheel;
        r.valid = s.wheel_ppm >= 1.0f;
        r.fallback = true;
        return r;
    }
    return r; // nincs érvényes jel: 0 km/h, valid=false
}

// ------------------------------------------------------------------------- kalibrálás
bool WheelCalibration::compute(float &ppm, const char **error) const {
    const char *dummy = nullptr;
    const char **e = error ? error : &dummy;
    ppm = 0.0f;
    if (pulses == 0) {
        *e = tr("Nincs számolt impulzus");
        return false;
    }
    if (distance_m < 10.0f) {
        *e = tr("A mérési távolság legalább 10 m legyen");
        return false;
    }
    ppm = static_cast<float>(pulses) * 100.0f / distance_m;
    if (ppm < 1.0f || ppm > 100000.0f) {
        *e = tr("Irreális eredmény");
        return false;
    }
    *e = "";
    return true;
}

// ------------------------------------------------------------------------- motor
MotorOutput MotorController::step(const Settings &s, float dt, float target_rpm, float actual_rpm, bool direct) {
    MotorOutput o;
    if (direct) {
        // saját szabályzású motor (Keya): a kimenet maga a cél (a fordulat 100 %-ához viszonyítva)
        const float max_rpm = s.motor_max_rpm > 0.1f ? s.motor_max_rpm : 0.1f;
        if (target_rpm <= 0.01f) {
            run_time_ = 0.0f;
            out_ = 0.0f;
            return o;
        }
        run_time_ += dt;
        out_ = clampf(target_rpm / max_rpm * 100.0f, 0.0f, 100.0f);
        o.pwm_pct = out_;
        o.saturated = target_rpm > max_rpm * 1.001f;
        o.error_pct = (actual_rpm - target_rpm) / target_rpm * 100.0f;
        return o;
    }
    const float down_rate = 100.0f / (s.ramp_down_s > 0.01f ? s.ramp_down_s : 0.01f);
    const float up_rate = 100.0f / (s.ramp_up_s > 0.01f ? s.ramp_up_s : 0.01f);
    if (target_rpm <= 0.01f) {
        run_time_ = 0.0f;
        out_ -= down_rate * dt;
        if (out_ < 0.0f) out_ = 0.0f;
        o.pwm_pct = out_;
        return o;
    }
    run_time_ += dt;
    const float max_rpm = s.motor_max_rpm > 0.1f ? s.motor_max_rpm : 0.1f;
    const float gain = static_cast<float>(s.reg_gain);
    const float ff = target_rpm / max_rpm * 100.0f;
    const float err_pct = (target_rpm - actual_rpm) / max_rpm * 100.0f;
    const float kp = 0.06f * gain;
    const float ki = 0.12f * gain;
    const float raw_cmd = ff + kp * err_pct + integral_;
    const bool sat_hi = raw_cmd >= s.pwm_max_pct && err_pct > 0.0f;
    const bool sat_lo = raw_cmd <= s.pwm_min_pct && err_pct < 0.0f;
    // integrálás csak felfutás után és nem a telítés irányába (anti-windup)
    if (run_time_ > 0.6f && !sat_hi && !sat_lo) integral_ = clampf(integral_ + ki * err_pct * dt, -60.0f, 60.0f);
    const float cmd = clampf(ff + kp * err_pct + integral_, s.pwm_min_pct, s.pwm_max_pct);
    if (cmd > out_) out_ = out_ + up_rate * dt > cmd ? cmd : out_ + up_rate * dt;
    else out_ = out_ - down_rate * dt < cmd ? cmd : out_ - down_rate * dt;
    o.pwm_pct = out_;
    o.saturated = out_ >= s.pwm_max_pct - 0.01f && (target_rpm - actual_rpm) / target_rpm > 0.03f;
    o.error_pct = (actual_rpm - target_rpm) / target_rpm * 100.0f;
    return o;
}

// ------------------------------------------------------------------------- vezérlő
void Seeder::drive_motor(int i, float pwm, bool rev, float dt) {
    if (!motor_reversible(settings_)) rev = false;
    if (rev != dir_rev_[i]) {
        // irányváltás: előbb 0, 100 ms holtidő, utána az új irány
        outputs_.motor_pwm_pct[i] = 0.0f;
        dir_dead_s_[i] += dt;
        if (dir_dead_s_[i] >= 0.1f) {
            dir_rev_[i] = rev;
            dir_dead_s_[i] = 0.0f;
        }
    } else {
        dir_dead_s_[i] = 0.0f;
        outputs_.motor_pwm_pct[i] = pwm;
    }
    outputs_.motor_rev[i] = dir_rev_[i];
}

Seeder::Seeder() : settings_(default_settings()) { update_crank_result(); }

void Seeder::load(const Settings &settings, const Persistent &persistent) {
    settings_ = settings;
    normalize(settings_);
    if (persistent.magic == Persistent::MAGIC && (persistent.version == Persistent::VERSION || persistent.version == 2)) {
        persistent_ = persistent;   // 2-es: a rövidebb blob végén lévő új mezők alapértéken jönnek
        persistent_.version = Persistent::VERSION;
    } else if (persistent.magic == Persistent::MAGIC && persistent.version == 1) {
        // 1-es változat: a régi mezők megmaradnak, az újak alapértéket kapnak
        persistent_ = Persistent{};
        persistent_.day = persistent.day;
        persistent_.total = persistent.total;
        for (int i = 0; i < MAX_METERS; ++i) persistent_.motor_integral[i] = persistent.motor_integral[i];
        persistent_.cooler_manual = persistent.cooler_manual;
    } else {
        persistent_ = Persistent{};
    }
    for (int i = 0; i < MAX_METERS; ++i) {
        motor_[i].reset();
        motor_[i].restore(persistent_.motor_integral[i]);
        meter_rate_[i].reset();
    }
    cooler_manual_on_ = false;
    wheel_rate_.reset();
    fan_rate_.reset();
    master_ = false; // indításkor mindig KI: hiba / újraindulás ne indítson vetést
    prefill_ = PrefillState::Idle;
    crank_ = CrankCalibration{};
    update_crank_result();
}

bool Seeder::set_param(std::uint16_t id, float value) {
    const bool changed = apply_param(settings_, id, value);
    if (changed) {
        settings_dirty = true;
        if (id == P_drive_type || id == P_motor_max_rpm) {
            for (auto &m : motor_) m.reset();
            prefill_ = PrefillState::Idle;
            crank_.motor_running = false;
            crank_.hold = false;
        }
        update_crank_result();
    }
    return changed;
}

bool Seeder::set_param_str(std::uint16_t id, const char *value) {
    if (!param_set_str(settings_, id, value)) return false;
    settings_dirty = true;
    return true;
}

void Seeder::replace_settings(const Settings &s) {
    const int old_drive = settings_.drive_type;
    settings_ = s;
    normalize(settings_);
    if (old_drive != settings_.drive_type) {
        for (auto &m : motor_) m.reset();
        prefill_ = PrefillState::Idle;
    }
    settings_dirty = true;
    update_crank_result();
}

// --- kezelőparancsok ---------------------------------------------------------------------
void Seeder::set_master(bool on) {
    if (!electric_drive(settings_)) {
        if (on) say(tr("Talajhajtásnál a vetést a munkakapcsoló indítja"));
        master_ = false;
        return;
    }
    if (master_ && !on) persistent_dirty = true;
    if (on) {
        crank_.hold = false;
        crank_.motor_running = false;
        crank_.session = false;
    }
    if (on && !master_)
        for (auto &j : jam_) j.release();   // a vetés újraindítása oldja a beszorulás miatti leállást
    master_ = on;
    if (!on && prefill_ == PrefillState::AfterRun) prefill_ = PrefillState::Idle;
}

void Seeder::stop_all() {
    set_master(false);
    crank_hold(false);
    prefill_stop();
    motor_tune_stop();
    jam_test_stop();
}
bool Seeder::service_requested() const {
    return crank_.hold || prefill_ != PrefillState::Idle || tuner_.active() || jam_[0].testing() || jam_[1].testing();
}

void Seeder::set_meter(int i, bool on) {
    if (i >= 0 && i < MAX_METERS) meter_enable_[i] = on;
}
void Seeder::toggle_meter(int i) {
    if (i >= 0 && i < meter_count(settings_)) meter_enable_[i] = !meter_enable_[i];
}

void Seeder::toggle_section_auto() {
    switch (settings_.sec_src) {
    case 1:
        if (!settings_.tc_enable || !settings_.tc_sec) {
            say(tr("A TC-SEC ki van kapcsolva a beállításokban"));
            return;
        }
        if (!status_.tc_connected && !sec_auto_) {
            say(tr("Nincs Task Controller kapcsolat"));
            return;
        }
        break;
    case 2:
        if (!settings_.aog_enable) {
            say(tr("Az AgOpenGPS kapcsolat ki van kapcsolva a beállításokban"));
            return;
        }
        if (!status_.aog_connected && !sec_auto_) {
            say(tr("Nincs AgOpenGPS kapcsolat"));
            return;
        }
        break;
    default:
        sec_auto_ = false;
        say(tr("Nincs automata szakaszolás (Szakaszolás forrása: Nincs)"));
        return;
    }
    sec_auto_ = !sec_auto_;
    say(sec_auto_ ? (settings_.sec_src == 2 ? tr("Automata szakaszolás (AgOpenGPS)") : tr("Automata szakaszolás (TC)"))
                  : tr("Kézi szakaszolás"));
}

void Seeder::set_auto(bool on) {
    if (!on && !electric_drive(settings_)) {
        say(tr("Kézi adagolás csak elektromos hajtásnál"));
        return;
    }
    if (!on && !manual_) {
        // a kézi fordulat az aktuális automata fordulatról indul, hogy ne ugorjon
        const float max_rpm = settings_.motor_max_rpm > 1.0f ? settings_.motor_max_rpm : 1.0f;
        float rpm = 0.0f;
        for (const auto &m : status_.meter) rpm = m.target_rpm > rpm ? m.target_rpm : rpm;
        if (rpm > 0.5f) manual_pct_ = clampf(std::round(rpm / max_rpm * 100.0f), 0.0f, 100.0f);
    }
    if (manual_ == !on) return;
    manual_ = !on;
    say(manual_ ? tr("Kézi adagolás: a +/− a motorfordulatot lépteti") : tr("Automata adagolás"));
}

bool Seeder::copy_meter(int from) {
    if (meter_count(settings_) < 2) {
        say(tr("Csak két adagolónál"));
        return refuse(Refusal::NoSuchUnit);
    }
    if (from < 0 || from > 1) return false;
    const int to = 1 - from;
    set_param(to == 1 ? P_rate2 : P_rate1, rate_setting(settings_, from));
    set_param(to == 1 ? P_cal2_kg_rev : P_cal1_kg_rev, cal_kg_rev(settings_, from));
    say(from == 0 ? tr("1. adagoló leforgatása átmásolva a 2.-ra") : tr("2. adagoló leforgatása átmásolva az 1.-re"));
    return true;
}

bool Seeder::crank_copy_to_other() {
    if (crank_.hold) {
        say(tr("Előbb állítsd le a leforgatást"));
        return refuse(Refusal::Busy);
    }
    // ha van mentetlen mérés, előbb a kiválasztott adagolóhoz mentjük
    update_crank_result();
    if (crank_result_.kg_per_rev > 0.0 && !crank_save()) return false;
    return copy_meter(crank_.meter < meter_count(settings_) ? crank_.meter : 0);
}

void Seeder::rate_step(int dir) {
    if (manual_) {
        manual_pct_ = clampf(manual_pct_ + (dir > 0 ? 1.0f : -1.0f) * settings_.rate_step_pct, 0.0f, 100.0f);
        return;
    }
    const int next = rate_offset_steps_ + (dir > 0 ? 1 : -1);
    if (std::fabs(static_cast<float>(next) * settings_.rate_step_pct) <= 50.0f) rate_offset_steps_ = next;
}

void Seeder::toggle_lamp(int i) {
    if (i >= 0 && i < 2 && settings_.lights_enable) lamp_[i] = !lamp_[i];
}
bool Seeder::set_lamp(int i, int state) {
    if (i < 0 || i >= 2 || !settings_.lights_enable) return false;
    if (state == 2) lamp_[i] = !lamp_[i];
    else lamp_[i] = state != 0;
    return true;
}
void Seeder::set_external_stop(bool held) {
    if (held && !ext_stop_) {   // felfutó él: minden motoros műveletet azonnal leállít
        ++ext_stop_count_;
        const bool busy = crank_.hold || tuner_.active() || jam_[0].testing() || jam_[1].testing();
        crank_hold(false);
        motor_tune_stop();
        jam_test_stop();
        if (busy) say(tr("STOP (külső kijelző)"));
    }
    ext_stop_ = held;
}
void Seeder::toggle_valve() {
    if (settings_.valve_enable) valve_ = !valve_;
}
void Seeder::toggle_cooler_mode() {
    persistent_.cooler_manual = persistent_.cooler_manual ? 0 : 1;
    cooler_manual_on_ = cooler_on_; // átváltáskor a ventilátor állapota nem ugrik
    persistent_dirty = true;
}
void Seeder::toggle_cooler() {
    if (!persistent_.cooler_manual) {
        say(tr("A hűtőventilátor automata módban van"));
        return;
    }
    cooler_manual_on_ = !cooler_manual_on_;
}

bool Seeder::cooler_reverse() {
    if (!settings_.temp_enable || !settings_.rev_enable) {
        say(tr("A visszafúvás nincs engedélyezve (Olajhőmérséklet beállítások)"));
        return false;
    }
    if (rev_ == RevState::Idle) {
        rev_ = RevState::StopBefore;
        rev_timer_ = 0.0f;
        say(tr("Visszafúvás: a ventilátor leáll, utána irányt vált"));
    } else if (rev_ == RevState::StopBefore) {
        rev_ = RevState::Idle;
        say(tr("Visszafúvás megszakítva"));
    } else if (rev_ == RevState::Reverse) {
        rev_ = RevState::StopAfter;   // biztonságos visszaváltás: előbb leáll
        rev_timer_ = 0.0f;
        say(tr("Visszafúvás leállítva"));
    }
    return true;
}

bool Seeder::prefill_start() {
    if (!electric_drive(settings_)) {
        say(tr("Feltöltés csak elektromos adagolóhajtással"));
        return false;
    }
    if (crank_.hold) {
        say(tr("Előbb állítsd le a leforgatást"));
        return false;
    }
    prefill_ = settings_.prefill_time_s > 0.05f ? PrefillState::Filling : PrefillState::AfterRun;
    prefill_timer_ = prefill_ == PrefillState::Filling ? settings_.prefill_time_s : settings_.prefill_after_s;
    say(tr("Csőfeltöltés"));
    return true;
}
void Seeder::prefill_stop() { prefill_ = PrefillState::Idle; }

void Seeder::reset_day() {
    persistent_.day = Totals{};
    persistent_dirty = true;
}

// --- TC ---------------------------------------------------------------------------------
void Seeder::tc_set_section_setpoint(int i, bool on) {
    if (i >= 0 && i < MAX_SECTIONS) tc_setpoint_[i] = on;
}
void Seeder::tc_set_rate(int meter, float kg_ha) {
    if (meter < 0 || meter >= MAX_METERS) return;
    tc_rate_[meter] = kg_ha < 0.0f ? 0.0f : kg_ha;
    tc_rate_has_[meter] = true;
    tc_rate_valid_ = true;
}
void Seeder::tc_clear_rate() {
    tc_rate_valid_ = false;
    for (bool &h : tc_rate_has_) h = false;
}

// --- kerékkalibrálás -------------------------------------------------------------------------
void Seeder::wheel_cal_start() {
    const float d = wheel_cal_.distance_m;
    wheel_cal_ = WheelCalibration{};
    wheel_cal_.distance_m = d;
    wheel_cal_.state = CalState::Running;
}
void Seeder::wheel_cal_stop() {
    if (wheel_cal_.state == CalState::Running) wheel_cal_.state = CalState::Stopped;
}
void Seeder::wheel_cal_cancel() {
    const float d = wheel_cal_.distance_m;
    wheel_cal_ = WheelCalibration{};
    wheel_cal_.distance_m = d;
}
void Seeder::wheel_cal_set_pulses(std::uint32_t pulses) {
    if (wheel_cal_.state == CalState::Stopped) wheel_cal_.pulses = pulses;
}
void Seeder::wheel_cal_set_distance(float m) { wheel_cal_.distance_m = clampf(m, 10.0f, 1000.0f); }
bool Seeder::wheel_cal_save() {
    if (wheel_cal_.state != CalState::Stopped) return false;
    float ppm = 0.0f;
    if (!wheel_cal_.compute(ppm, nullptr)) return false;
    set_param(P_wheel_ppm, ppm);
    wheel_cal_cancel();
    return true;
}

// --- leforgatás --------------------------------------------------------------------------------
double Seeder::crank_effective_revs() const {
    double n = crank_.counted_revs;
    if (n <= 0.0) return 0.0;
    // fél fordulatos cél (42,5) kevés impulzusos jeladóval: a 42 egész után a felet a kezelő kézzel teszi rá
    const double whole = std::floor(chart::turns(crank_.turn_option, settings_.crank_turns_10));
    if (crank_half_by_hand() && std::fabs(n - whole) < 0.01) n += 0.5;
    return n;
}
float Seeder::crank_target_rpm(double left, float since_pulse_s) const {
    // motoros leforgatás: beállított (vagy automatikus) fordulat; a cél előtti utolsó fordulaton lassít a pontos
    // megállásért, de nem a motor biztos forgási határa alá (terhelés alatt – vetőmaggal – se akadjon meg)
    const Settings &S = settings_;
    const float max_rpm = S.motor_max_rpm > 1.0f ? S.motor_max_rpm : 1.0f;
    float base = S.crank_rpm > 0.0f ? S.crank_rpm : std::min(max_rpm * 0.5f, 40.0f);
    base = std::min(base, max_rpm);
    if (!S.crank_autostop || left >= 1.0) return base;
    const float floor_rpm = max_rpm * std::min(0.9f, 1.5f * S.pwm_min_pct / 100.0f);   // ff ≈ 1,5 × PWM min
    float slow = std::max(base * 0.6f, floor_rpm);
    if (since_pulse_s > 0.5f) slow = base;   // megakadt (nem jön impulzus): vissza a teljes fordulatra
    return std::min(slow, base);
}

bool Seeder::crank_half_by_hand() const {
    const double target = chart::turns(crank_.turn_option, settings_.crank_turns_10);
    return meter_pulses_per_rev(settings_) < 2 && target - std::floor(target) > 0.25;
}
void Seeder::update_crank_result() {
    const int m = crank_.meter < meter_count(settings_) ? crank_.meter : 0;
    float sum = 0.0f;
    for (int i = 0; i < crank_.weight_count; ++i) sum += crank_.weights[i];
    crank_.measured_kg = sum;
    crank_.motor_revs_done = crank_.counted_revs;
    crank_result_ = chart::calculate(crank_.crop, rate_setting(settings_, m), crank_.turn_option, crank_.measured_kg,
                                     crank_.hectares, crank_.test_scale, crank_effective_revs(),
                                     settings_.crank_turns_10);
    status_.crank = crank_;
    status_.crank_result = crank_result_;
}
bool Seeder::crank_set_meter(int meter) {
    if (crank_.hold) return refuse(Refusal::Busy);
    crank_.meter = meter >= 0 && meter < meter_count(settings_) ? meter : 0;
    crank_reset_count();
    return true;
}
int Seeder::tank_fill_count(const Settings &S) {
    if (S.tank_fill <= 0) return 0;
    return (S.tank_fill == 2 && tank_count(S) >= 2 && meter_count(S) >= 2) ? 2 : 1;
}
bool Seeder::tank_set(int i, float kg) {
    const int n = tank_fill_count(settings_);
    if (i < 0 || i >= n || !(kg >= 0.0f) || kg > 100000.0f) return false;
    persistent_.tank_kg[i] = kg;
    persistent_.tank_ref_kg[i] = kg;
    persistent_dirty = true;
    return true;
}
bool Seeder::tank_add(int i, float kg) {
    const int n = tank_fill_count(settings_);
    if (i < 0 || i >= n || !(kg > 0.0f) || kg > 100000.0f) return false;
    persistent_.tank_kg[i] += kg;
    persistent_.tank_ref_kg[i] = persistent_.tank_kg[i];
    persistent_dirty = true;
    return true;
}

void Seeder::crank_set_crop(int crop) {
    if (crop >= 0 && crop < chart::crop_count()) crank_.crop = crop;
    update_crank_result();
}
void Seeder::profile_changed(bool apply_turns) {
    const chart::Table &t = chart::table();
    if (apply_turns) {   // új táblázat (feltöltés): a növényenként tanult terhelési alapszintek érvénytelenek
        if (!t.builtin && t.turns10 > 0.0f) set_param(P_crank_turns_10, t.turns10);
        for (auto &l : persistent_.crop_load) l = 0.0f;
        for (auto &c : persistent_.meter_crop) c = -1;
        persistent_dirty = true;
    }
    if (crank_.crop >= t.ncrop) crank_.crop = 0;
    for (auto &c : persistent_.meter_crop)
        if (c >= t.ncrop) c = -1;
    update_crank_result();
}
bool Seeder::crank_set_turns(int option) {
    const bool ok = option >= 0 && option < chart::TURN_OPTIONS;
    if (ok) crank_.turn_option = option;
    crank_.target_reached = crank_.counted_revs >= chart::turns(crank_.turn_option, settings_.crank_turns_10) - 0.01;
    update_crank_result();
    return ok ? true : refuse(Refusal::BadParam);
}
void Seeder::crank_set_test_scale(float scale) {
    crank_.test_scale = clampf(scale, 0.0f, 200.0f);
    update_crank_result();
}
void Seeder::crank_set_hectares(float ha) {
    crank_.hectares = clampf(ha, 0.0f, 10000.0f);
    update_crank_result();
}
void Seeder::crank_set_measured(float kg) {
    // a teljes mért tömeg megadása (pl. a VT számmezőjéből): a részmérések helyére egy tétel kerül
    crank_.weight_count = 0;
    kg = clampf(kg, 0.0f, 500.0f);
    if (kg > 0.0f) crank_.weights[crank_.weight_count++] = kg;
    update_crank_result();
}
bool Seeder::crank_add_weight(float kg) {
    if (!(kg > 0.0f)) {
        say(tr("A tömeg legyen nagyobb 0-nál"));
        return refuse(Refusal::BadParam);
    }
    if (crank_.weight_count >= CrankCalibration::MAX_WEIGHTS) {
        say(tr("Legfeljebb 10 részmérés lehet"));
        return refuse(Refusal::ListFull);
    }
    crank_.weights[crank_.weight_count++] = clampf(kg, 0.0f, 500.0f);
    update_crank_result();
    static char msg[48];   // say() a mutatót tárolja
    std::snprintf(msg, sizeof(msg), tr("%d. mérés hozzáadva"), crank_.weight_count);
    say(msg);
    return true;
}
bool Seeder::crank_del_weight(int index) {
    if (index < 0 || index >= crank_.weight_count) return refuse(Refusal::BadParam);
    for (int i = index; i + 1 < crank_.weight_count; ++i) crank_.weights[i] = crank_.weights[i + 1];
    crank_.weights[--crank_.weight_count] = 0.0f;
    update_crank_result();
    return true;
}
void Seeder::crank_clear_weights() {
    crank_.weight_count = 0;
    for (float &w : crank_.weights) w = 0.0f;
    update_crank_result();
}
bool Seeder::crank_take_scale() {
    if (!settings_.scale_enable || !status_.scale.valid) {
        say(tr("Nincs érvényes mérlegadat"));
        return refuse(settings_.scale_enable ? Refusal::NoScaleData : Refusal::NotSupported);
    }
    if (status_.scale.net_kg <= 0.0f) {
        say(tr("A mérleg üres (előbb tárázz, majd tedd rá a vödröt)"));
        return refuse(Refusal::ScaleEmpty);
    }
    return crank_add_weight(status_.scale.net_kg);
}
bool Seeder::crank_save() {
    update_crank_result();
    if (crank_result_.kg_per_rev <= 0.0) {
        say(tr("Előbb add meg a lemért tömeget"));
        return refuse(Refusal::NoWeight);
    }
    const int m = crank_.meter < meter_count(settings_) ? crank_.meter : 0;
    set_param(m == 1 ? P_cal2_kg_rev : P_cal1_kg_rev, static_cast<float>(crank_result_.kg_per_rev));
    persistent_.meter_crop[m] = static_cast<std::int8_t>(crank_.crop);   // terhelési alapszint ehhez a növényhez
    persistent_dirty = true;
    crank_.session = false;
    say(tr("Kg/fordulat elmentve"));
    return true;
}
bool Seeder::crank_hold(bool pressed, float timeout_s) {
    if (!pressed) {
        crank_.hold = false;
        crank_hold_timer_ = 0.0f;
        return true;
    }
    if (!electric_drive(settings_)) {
        say(tr("Motoros leforgatás csak elektromos hajtással (talajhajtásnál kézzel tekerj)"));
        return refuse(Refusal::NotElectric);
    }
    if (ext_stop_) {   // a külső kijelző STOP gombja nyomva: nem indulhat
        say(tr("A külső kijelző STOP gombja nyomva"));
        return refuse(Refusal::ExternalStop);
    }
    if (master_ || status_.moving) {
        say(tr("Leforgatás csak álló gépnél, vetés KI állapotban"));
        return refuse(status_.moving ? Refusal::Moving : Refusal::Metering);
    }
    if (tuner_.active()) {
        say(tr("Önhangolás folyamatban"));
        return refuse(Refusal::Tuning);
    }
    if (settings_.crank_autostop && crank_.target_reached) {
        if (!crank_.hold) say(tr("Elérted a célfordulatot – mérd le, vagy nullázd a számlálót"));
        return refuse(Refusal::TargetReached);
    }
    if (!crank_.hold) {
        prefill_ = PrefillState::Idle;
        if (!crank_.session) {
            crank_.session = true;
            crank_last_whole_ = static_cast<int>(crank_.counted_revs);
        }
        motor_[crank_.meter].reset();
    }
    crank_.hold = true;
    crank_hold_timer_ = timeout_s > 0.05f ? timeout_s : 0.05f;
    return true;
}
// --- motor önhangolás --------------------------------------------------------------------------------
bool Seeder::motor_tune_start(int meter) {
    const Settings &S = settings_;
    if (!electric_drive(S)) {
        say(tr("Önhangolás csak elektromos hajtással"));
        return false;
    }
    if (meter < 0 || meter >= meter_count(S)) {
        say(tr("Nincs ilyen adagoló"));
        return false;
    }
    if (master_ || status_.moving) {
        say(tr("Önhangolás csak álló gépnél, vetés KI állapotban"));
        return false;
    }
    if (crank_.hold || prefill_ != PrefillState::Idle) {
        say(tr("Előbb állítsd le a leforgatást / csőfeltöltést"));
        return false;
    }
    if (keya_drive(S)) {
        say(tr("Keya CAN-motornál nincs önhangolás (a motor maga szabályoz)"));
        return false;
    }
    if (S.encoder_ppr < 10) {
        say(tr("Az önhangoláshoz legalább 10 imp/ford enkóder kell"));
        return false;
    }
    tuner_.start(meter, S.pwm_max_pct);
    say(meter == 0 ? tr("Önhangolás indul: 1. adagoló – tégy alá edényt") : tr("Önhangolás indul: 2. adagoló – tégy alá edényt"));
    return true;
}

void Seeder::motor_tune_stop() {
    if (tuner_.active()) {
        tuner_.abort(tr("Megszakítva"));
        say(tr("Önhangolás megszakítva"));
    }
}

bool Seeder::motor_tune_accept() {
    if (tuner_.phase() != TunePhase::Done || !tuner_.result().valid) {
        say(tr("Nincs elfogadható mérés"));
        return false;
    }
    const TuneResult r = tuner_.result();
    set_param(P_motor_max_rpm, std::round(r.max_rpm * 2.0f) / 2.0f);
    set_param(P_pwm_min_pct, std::round(r.pwm_min));
    set_param(P_reg_gain, static_cast<float>(r.gain));
    for (auto &m : motor_) m.reset();
    tuner_.clear();
    say(tr("Önhangolás eredménye mentve (kézzel tovább állítható)"));
    return true;
}

void Seeder::motor_tune_discard() {
    if (tuner_.active()) tuner_.abort(tr("Megszakítva"));
    tuner_.clear();
}

// --- beszorulás-kezelés -------------------------------------------------------------------------------
JamConfig Seeder::jam_config() const {
    const Settings &S = settings_;
    JamConfig c;
    c.reverse_enabled = S.unjam_enable != 0 && motor_reversible(S);
    c.reverse_deg = S.unjam_deg;
    c.tries = S.unjam_tries;
    c.detect_s = S.jam_detect_s;
    c.ppr = meter_pulses_per_rev(S);
    c.pwm_min = S.pwm_min_pct;
    c.pwm_max = S.pwm_max_pct;
    c.deadband = S.motor_deadband_pct;
    return c;
}

void Seeder::update_load(int i, int k, const MotorOutput &mo, float target_rpm, float dt, bool override) {
    // terhelési mutató: a mért fordulat a PWM-hez várt fordulathoz képest (önhangolási egyenes), a növénynél
    // tanult alapszinthez viszonyítva (100 = szokásos, nagyobb = nehezebben forog)
    const Settings &S = settings_;
    MeterStatus &m = status_.meter[i];
    const int crop = persistent_.meter_crop[i];
    m.crop = crop;
    const int slot = crop >= 0 && crop < Persistent::LOAD_CROPS - 1 ? crop : Persistent::LOAD_CROPS - 1;
    float &base = persistent_.crop_load[slot];
    const float db = S.motor_deadband_pct < 90.0f ? S.motor_deadband_pct : 90.0f;
    const float pwm = mo.pwm_pct;
    const float exp_rpm = pwm > db + 1.0f ? (pwm - db) / (100.0f - db) * S.motor_max_rpm : 0.0f;
    if (override || target_rpm <= 0.5f || exp_rpm < 1.0f || m.rpm < 0.5f || motor_[k].running_for() < 3.0f) {
        load_steady_s_[i] = 0.0f;
        if (target_rpm <= 0.5f) m.load_pct = -1.0f;
        return;
    }
    const float ratio = m.rpm / exp_rpm;
    if (std::fabs(mo.error_pct) < S.rate_tol_pct) {
        load_steady_s_[i] += dt;
        if (load_steady_s_[i] > 10.0f) {
            if (base <= 0.0f) base = ratio;
            else base += (ratio - base) * dt / 60.0f;   // lassú tanulás (~1 perc)
        }
    } else {
        load_steady_s_[i] = 0.0f;
    }
    m.load_pct = base > 0.0f && ratio > 0.05f ? base / ratio * 100.0f : -1.0f;
}

bool Seeder::jam_test_start(int meter) {
    const Settings &S = settings_;
    if (!electric_drive(S)) {
        say(tr("Visszafordítás csak elektromos hajtással"));
        return false;
    }
    if (!motor_reversible(S)) {
        say(tr("Visszafordításhoz irányváltós bekötés kell (PWM + DIR vagy IBT-2)"));
        return false;
    }
    if (meter < 0 || meter >= meter_count(S)) {
        say(tr("Nincs ilyen adagoló"));
        return false;
    }
    if (master_ || status_.moving || crank_.hold || tuner_.active() || prefill_ != PrefillState::Idle) {
        say(tr("Próba csak álló gépnél, vetés KI állapotban"));
        return false;
    }
    const int k = shared_motor(S) ? 0 : meter;
    jam_test_meter_ = meter;
    if (!jam_[k].start_test(jam_config())) return false;
    say(meter == 0 ? tr("Visszafordítás próba: 1. adagoló") : tr("Visszafordítás próba: 2. adagoló"));
    return true;
}

void Seeder::jam_test_stop() {
    for (auto &j : jam_) j.stop_test();
}

void Seeder::crank_reset_count() {
    crank_.meter_pulses = 0;
    crank_.counted_revs = 0.0f;
    crank_.motor_revs_done = 0.0f;
    crank_.target_reached = false;
    const float ppr = meter_pulses_per_rev(settings_);
    crank_.armed = ppr >= 4;   // sok impulzusnál (enkóder) nem kell nullpontot keresni
    crank_.session = true;
    crank_idle_s_ = 0.0f;
    crank_last_whole_ = 0;
    crank_last_reached_ = false;
    update_crank_result();
}

// --- mérleg, nyomás ----------------------------------------------------------------------------
bool Seeder::scale_tare() {
    if (!scale_has_) {
        say(tr("Nincs mérlegadat"));
        return refuse(Refusal::NoScaleData);
    }
    set_param(P_scale_offset, std::round(scale_filtered_));
    say(tr("Mérleg nullázva (tára)"));
    return true;
}
bool Seeder::scale_calibrate(float known_kg) {
    if (!scale_has_ || known_kg <= 0.0f) {
        say(tr("Tegyél fel ismert súlyt és add meg a tömegét"));
        return false;
    }
    const float diff = scale_filtered_ - settings_.scale_offset;
    const float factor = diff / known_kg;
    if (!(std::fabs(factor) >= 1.0f)) {
        say(tr("A mérleg nem érzékel terhelést"));
        return false;
    }
    set_param(P_scale_factor, std::fabs(factor));
    if (factor < 0.0f) say(tr("Kalibrálva (fordított bekötésű cella)"));
    else say(tr("Mérleg kalibrálva"));
    return true;
}
bool Seeder::tscale_tare() {
    if (!tscale_has_) {
        say(tr("Nincs tartálymérleg-adat"));
        return false;
    }
    set_param(P_tscale_offset, std::round(tscale_filtered_));
    say(tr("Tartálymérleg nullázva (üres tartály)"));
    return true;
}
bool Seeder::tscale_calibrate(float known_kg) {
    if (!tscale_has_ || known_kg <= 0.0f) {
        say(tr("Tegyél a tartályba ismert súlyt és add meg a tömegét"));
        return false;
    }
    const float factor = (tscale_filtered_ - settings_.tscale_offset) / known_kg;
    if (!(std::fabs(factor) >= 1.0f)) {
        say(tr("A tartálymérleg nem érzékel terhelést"));
        return false;
    }
    set_param(P_tscale_factor, std::fabs(factor));
    say(factor < 0.0f ? tr("Tartálymérleg kalibrálva (fordított bekötés)") : tr("Tartálymérleg kalibrálva"));
    return true;
}
bool Seeder::pressure_calibrate(float known_bar) {
    if (!settings_.pressure_enable || !status_.pressure_ok || pressure_raw_bar_ <= 0.5f) {
        say(tr("Nincs érvényes nyomásjel (legyen nyomás alatt)"));
        return false;
    }
    const float factor = (known_bar - settings_.pressure_zero_bar) / pressure_raw_bar_;
    if (factor < PARAMS[P_pressure_cal].min || factor > PARAMS[P_pressure_cal].max) {
        say(tr("Túl nagy eltérés (ellenőrizd a méréshatárt és a jeltípust)"));
        return false;
    }
    set_param(P_pressure_cal, factor);
    say(tr("Nyomásmérés kalibrálva"));
    return true;
}

// --- szimuláció ----------------------------------------------------------------------------------
void Seeder::update_simulation(TickInputs &in, float dt) {
    const Settings &S = settings_;
    in.fan = make_pulses(static_cast<float>(S.sim_fan_rpm) / 60.0f * static_cast<float>(S.fan_ppr), dt, sim_acc_[0],
                         sim_since_[0]);
    // munkakapcsoló: lent
    in.work_contact = S.work_sw != 2;
    // tartályok: tele
    in.hopper_contact[0] = S.hopper1_nc != 0;
    in.hopper_contact[1] = S.hopper2_nc != 0;
    const bool elec = electric_drive(S);
    for (int i = 0; i < MAX_METERS; ++i) {
        float rpm = 0.0f;
        if (elec) {
            // motor: a PWM-ből kissé lassabban forog, mint az előrecsatolás feltételezi (élethű eltérés)
            const float want = outputs_.motor_pwm_pct[i] / 100.0f * S.motor_max_rpm * 0.93f;
            sim_motor_rpm_[i] += (want - sim_motor_rpm_[i]) * dt / (0.25f + dt);
            rpm = sim_motor_rpm_[i];
        } else if (outputs_.clutch_drive[i] && status_.moving) {
            const float kg_rev = cal_kg_rev(S, i);
            rpm = kg_rev > 0.0f ? rate_setting(S, i) * status_.speed_kmh * meter_width(S, i) / 600.0f / kg_rev : 0.0f;
        }
        const float ppr = meter_pulses_per_rev(S);
        in.meter[i] = make_pulses(rpm / 60.0f * ppr, dt, sim_acc_[1 + i], sim_since_[1 + i]);
    }
}

// --- ciklus ------------------------------------------------------------------------------------------
void Seeder::tick(const TickInputs &input) {
    TickInputs in = input;
    const float dt = clampf(in.dt_s, 0.001f, 0.5f);
    const Settings &S = settings_;
    uptime_s_ += dt;
    const int n_met = meter_count(S);
    const int n_sec = section_count(S);
    const int n_tank = tank_count(S);
    const bool elec = electric_drive(S);
    const bool shared = shared_motor(S);   // egy motor + kuplungok
    if (!elec) {
        manual_ = false;   // talajhajtásnál nincs kézi mód
        master_ = false;   // és nincs vetés BE/KI gomb: a munkakapcsoló indít
    }
    // talajhajtásnál a vetés "be van kapcsolva": a munkakapcsoló (gép lent) és a haladás dönt
    const bool master = elec ? master_ : in.permission;
    const bool invert = S.out_invert != 0;

    if (S.sim_inputs) update_simulation(in, dt);

    // --- sebesség
    PulseSample wheel = in.wheel;
    if (S.sim_wheel) wheel = make_pulses(S.sim_speed / 3.6f * S.wheel_ppm / 100.0f, dt, sim_acc_[3], sim_since_[3]);
    if (wheel_cal_.state == CalState::Running) wheel_cal_.pulses += wheel.count;
    const float wheel_hz = wheel_rate_.update(dt, wheel, 4.0f);
    const float wheel_kmh = S.wheel_ppm >= 1.0f ? wheel_hz / S.wheel_ppm * 100.0f * 3.6f : 0.0f;
    const SpeedResult sp = select_speed(S, wheel_kmh, in.isobus);
    const bool moving = sp.valid && sp.kmh >= S.min_work_speed;

    // --- kerék – GPS eltérés (csúszás): referencia a GPS (AgOpenGPS / ISOBUS), ha a kerék nem az
    float ref_kmh = -1.0f;
    {
        const std::uint32_t to = static_cast<std::uint32_t>(S.speed_timeout_ms);
        auto fresh = [to](const IsobusSpeedValue &v) { return v.valid && v.age_ms <= to; };
        if (sp.valid && sp.used != SpeedSource::Wheel && sp.used != SpeedSource::Simulated) ref_kmh = sp.kmh;
        else if (fresh(in.isobus.aog)) ref_kmh = in.isobus.aog.kmh;
        else if (fresh(in.isobus.ground)) ref_kmh = in.isobus.ground.kmh;
        else if (fresh(in.isobus.nmea)) ref_kmh = in.isobus.nmea.kmh;
        else if (fresh(in.isobus.machine)) ref_kmh = in.isobus.machine.kmh;
    }
    const float ref_min = maxf(0.5f, S.min_work_speed);
    const float slip = (ref_kmh >= ref_min && S.wheel_ppm >= 1.0f) ? std::fabs(wheel_kmh - ref_kmh) / ref_kmh * 100.0f
                                                                    : -1.0f;
    if (S.slip_alarm_pct > 0.0f && slip >= 0.0f) {
        if (slip > S.slip_alarm_pct) {
            slip_timer_ += dt;
            if (slip_timer_ >= S.slip_delay_s) slip_alarm_ = true;
        } else {
            slip_timer_ = 0.0f;
            if (slip < S.slip_alarm_pct * 0.7f) slip_alarm_ = false;   // hiszterézis
        }
    } else {
        slip_timer_ = 0.0f;
        slip_alarm_ = false;
    }

    // --- munkakapcsoló (300 ms pergésszűrés)
    bool work_raw = true;
    if (S.work_sw == 1) work_raw = in.work_contact;
    else if (S.work_sw == 2) work_raw = !in.work_contact;
    if (S.work_sw == 0) {
        work_down_ = true;
        work_timer_ = 0.0f;
    } else if (work_raw != work_down_) {
        work_timer_ += dt;
        if (work_timer_ >= 0.3f) {
            work_down_ = work_raw;
            work_timer_ = 0.0f;
        }
    } else {
        work_timer_ = 0.0f;
    }

    // --- leürülésgátlók
    for (int i = 0; i < 2; ++i) {
        const bool nc = (i == 0 ? S.hopper1_nc : S.hopper2_nc) != 0;
        const bool empty_raw = i < n_tank && (nc ? !in.hopper_contact[i] : in.hopper_contact[i]);
        if (empty_raw != hopper_empty_[i]) {
            hopper_timer_[i] += dt;
            if (hopper_timer_[i] >= S.hopper_delay_s || i >= n_tank) {
                hopper_empty_[i] = empty_raw;
                hopper_timer_[i] = 0.0f;
            }
        } else {
            hopper_timer_[i] = 0.0f;
        }
    }

    // --- szakaszok (kézi + automata: ISOBUS TC-SEC vagy AgOpenGPS)
    if (S.sec_src == 0) sec_auto_ = false;
    const bool tc_auto = S.sec_src == 1 && S.tc_enable && S.tc_sec && sec_auto_ && in.tc_connected;
    const bool aog_auto = S.sec_src == 2 && S.aog_enable && sec_auto_ && in.aog.connected && in.aog.sections_valid;
    // a forrás kiesésekor a kezelő gombjai érvényesek (biztonságos visszaesés kézi módba)
    // TC automatában a munkakapcsoló csak akkor szól bele, ha így állították be
    const bool work_ok = (tc_auto && !S.work_sw_tc) ? true : work_down_;
    bool meter_on[MAX_METERS] = {false, false};
    for (int i = 0; i < n_met; ++i) {
        if (tc_auto) meter_on[i] = meter_enable_[i] && (n_sec == 2 ? tc_setpoint_[i] : tc_setpoint_[0]);
        else if (aog_auto)
            meter_on[i] = meter_enable_[i] && (n_sec == 2 ? ((in.aog.sections >> i) & 1u) != 0 : in.aog.sections != 0);
        else meter_on[i] = meter_enable_[i];
    }
    bool section_on[MAX_SECTIONS] = {false, false};
    if (n_sec == 2) {
        section_on[0] = meter_on[0];
        section_on[1] = meter_on[1];
    } else {
        section_on[0] = meter_on[0] || meter_on[1];
    }

    // --- csőfeltöltés (csak elektromos hajtás)
    if (!elec) prefill_ = PrefillState::Idle;
    const bool work_edge = S.work_sw != 0 && work_down_ && !last_work_down_ && master_;
    const bool master_edge = master_ && !last_master_ && work_down_;
    if (elec && S.prefill_auto && !crank_.motor_running && prefill_ == PrefillState::Idle && !moving &&
        (work_edge || master_edge))
        prefill_start();
    if (!elec && last_work_down_ && !work_down_) persistent_dirty = true;   // kiemeléskor mentjük a számlálókat
    last_work_down_ = work_down_;
    last_master_ = master_;
    if (prefill_ == PrefillState::Filling) {
        prefill_timer_ -= dt;
        if (prefill_timer_ <= 0.0f) {
            prefill_ = PrefillState::AfterRun;
            prefill_timer_ = S.prefill_after_s;
        }
    } else if (prefill_ == PrefillState::AfterRun) {
        prefill_timer_ -= dt;
        // kiemeléskor az utánfutás megszakad
        if (prefill_timer_ <= 0.0f || (S.work_sw != 0 && !work_down_)) prefill_ = PrefillState::Idle;
    }
    const bool prefill_active = prefill_ != PrefillState::Idle;

    // --- előírt érték
    const bool use_tc_rate = S.tc_enable && S.tc_geo && tc_rate_valid_ && in.tc_connected;
    const float offset_pct = static_cast<float>(rate_offset_steps_) * S.rate_step_pct;
    const bool run_cond = (master && work_ok && moving) || prefill_active;
    const float v_eff = prefill_active ? maxf(moving ? sp.kmh : 0.0f, S.prefill_speed_kmh) : (moving ? sp.kmh : 0.0f);

    // --- leforgatás: nyomva tartás (VT / web időkorláttal frissítve, gépre szerelt gomb közvetlenül)
    const bool btn = S.crank_btn && in.crank_button;
    if (elec) {
        if (btn && !crank_btn_last_) crank_hold(true, 0.2f);
        else if (btn && crank_.hold) crank_hold_timer_ = maxf(crank_hold_timer_, 0.2f);
        else if (!btn && crank_btn_last_) crank_hold(false);
        crank_btn_time_ = 0.0f;
    } else {
        // talajhajtás: 2 s nyomás = új leforgatás (számláló nullázása)
        crank_btn_time_ = btn ? crank_btn_time_ + dt : 0.0f;
        if (btn && crank_btn_time_ >= 2.0f && crank_btn_time_ - dt < 2.0f) {
            crank_reset_count();
            say(tr("Leforgatás: számláló nullázva (gépre szerelt gomb)"));
        }
    }
    crank_btn_last_ = btn;
    if (crank_.hold) {
        crank_hold_timer_ -= dt;
        if (crank_hold_timer_ <= 0.0f || master_ || moving || !elec) crank_.hold = false; // biztonság
    }
    bool crank_drive = false;
    // önhangolás: biztonsági leállítás
    if (tuner_.active() && (!elec || master_ || moving || crank_.hold || prefill_ != PrefillState::Idle ||
                            tuner_.meter() >= n_met))
        tuner_.abort(tr("Megszakítva (vetés BE / haladás / leforgatás)"));

    // --- adagolók
    Status &st = status_;
    float sown_w = 0.0f;
    bool any_running = false;
    for (int i = 0; i < MAX_METERS; ++i) {
        MeterStatus &m = st.meter[i];
        const bool exists = i < n_met;
        const float ppr = meter_pulses_per_rev(S);
        // egymotoros hajtásnál mindkét adagoló a motor enkóderét (IN3) látja
        const PulseSample &mp = in.meter[shared ? 0 : i];
        const float timeout = maxf(2.0f, S.meter_timeout_s);
        const float hz = meter_rate_[i].update(dt, mp, timeout);
        m.rpm = ppr > 0.0f ? hz * 60.0f / ppr : 0.0f;
        if (mp.count > 0) since_pulse_[i] = 0.0f;
        else since_pulse_[i] += dt;
        if (i == crank_.meter && mp.count > 0 && !(elec && run_cond) && !tuner_.active() &&
            jam_quiet_s_[shared ? 0 : i] <= 0.0f) {
            std::uint32_t c = mp.count;
            if (!crank_.armed) {   // nullpont: az első impulzus
                crank_.armed = true;
                --c;
            }
            crank_.meter_pulses += c;
            crank_.counted_revs = ppr > 0.0f ? static_cast<float>(crank_.meter_pulses) / ppr : 0.0f;
            crank_idle_s_ = 0.0f;
        }
        const float revs = ppr > 0.0f ? static_cast<float>(mp.count) / ppr : 0.0f;

        m.enabled = meter_enable_[i];
        m.section_on = meter_on[i];
        m.width_m = meter_width(S, i);
        const float base = use_tc_rate && tc_rate_has_[i] ? tc_rate_[i] : rate_setting(S, i);
        m.target_rate = base * (1.0f + offset_pct / 100.0f);
        const float kg_rev = cal_kg_rev(S, i);
        const bool drive = exists && meter_on[i] && run_cond;

        float target_rpm = 0.0f;
        const bool crank_this = elec && crank_.hold && crank_.meter == i && exists;
        const bool tune_this = elec && tuner_.active() && (shared ? i == 0 : tuner_.meter() == i) && exists;
        if (elec && (tune_this || tuner_.active())) {
            // önhangolás: a mért adagolót a hangoló vezérli közvetlenül, a másik áll
            // (egymotoros hajtásnál a motor forog, és csak a kiválasztott adagoló kuplungja zár)
            const float pwm = tune_this ? tuner_.step(dt, m.rpm, since_pulse_[i], mp.count, ppr) : 0.0f;
            motor_[i].reset();
            outputs_.motor_pwm_pct[i] = pwm;
            outputs_.clutch_drive[i] = shared && exists && tuner_.meter() == i;
            rev_req_[i] = false;
            alarms_.set(METER_JAM[i], false);
            m.running = pwm > 0.5f;
            rate_dev_timer_[i] = 0.0f;
            alarms_.set(METER_RATE[i], false);
        } else if (shared) {
            // egy motor hajtja mindkét adagolót: a motor a talajkereket helyettesíti, a kuplungok kapcsolnak
            if (i == 0) {
                float t = 0.0f;
                const bool any_drive = run_cond && (meter_on[0] || meter_on[1]);
                if (crank_.hold && crank_.meter < n_met) {
                    const double left = chart::turns(crank_.turn_option, S.crank_turns_10) - crank_.counted_revs;
                    if (S.crank_autostop && left <= 0.005) {
                        crank_.hold = false;
                    } else {
                        t = crank_target_rpm(left, since_pulse_[0]);
                        crank_drive = true;
                    }
                } else if (any_drive && manual_ && !prefill_active) {
                    t = manual_pct_ / 100.0f * S.motor_max_rpm;
                } else if (any_drive) {
                    // adagoló-fordulat / perc = km/h · m / 10 (ha/h) · fordulat/ha / 60
                    t = v_eff * S.width_m * S.crank_turns_10 / 60.0f;
                }
                const MotorOutput mo = motor_[0].step(S, dt, t, m.rpm, keya_drive(S));
                const JamCommand jc = jam_[0].step(jam_config(), dt, t > 0.5f, motor_[0].running_for(), mo.pwm_pct,
                                                   m.rpm, t, mp.count, since_pulse_[0], outputs_.motor_rev[0]);
                float pwm_out = mo.pwm_pct;
                if (jc.override) {
                    motor_[0].pause();
                    pwm_out = jc.pwm;
                }
                rev_req_[0] = jc.override && jc.reverse;
                alarms_.set(METER_JAM[0], jc.alarm);
                shared_target_rpm_ = jam_[0].testing() ? 0.0f : t;
                shared_pwm_ = pwm_out;
                outputs_.motor_pwm_pct[0] = pwm_out;
                update_load(0, 0, mo, t, dt, jc.override);
                const bool dev = t > 0.5f && !crank_.hold && !manual_ && !jam_[0].busy() &&
                                 motor_[0].running_for() > 3.0f &&
                                 (std::fabs(mo.error_pct) > S.rate_tol_pct || mo.saturated);
                rate_dev_timer_[0] = dev ? rate_dev_timer_[0] + dt : 0.0f;
                alarms_.set(METER_RATE[0], rate_dev_timer_[0] >= 5.0f);
                persistent_.motor_integral[0] = motor_[0].integral();
            } else {
                motor_[i].reset();
                outputs_.motor_pwm_pct[i] = 0.0f;
                rate_dev_timer_[i] = 0.0f;
                alarms_.set(METER_RATE[i], false);
                alarms_.set(METER_JAM[i], false);
                rev_req_[i] = false;
                m.load_pct = st.meter[0].load_pct;
                m.crop = st.meter[0].crop;
            }
            const bool clutch =
                exists && (jam_[0].testing() ? jam_test_meter_ == i
                                             : crank_.hold ? crank_.meter == i
                                                           : (meter_on[i] && shared_target_rpm_ > 0.0f));
            outputs_.clutch_drive[i] = clutch;
            target_rpm = clutch ? shared_target_rpm_ : 0.0f;
            m.running = clutch && shared_pwm_ > 0.5f && !rev_req_[0];
        } else if (elec) {
            if (crank_this) {
                const double left = chart::turns(crank_.turn_option, settings_.crank_turns_10) - crank_.counted_revs;
                if (S.crank_autostop && left <= 0.005) {
                    crank_.hold = false;
                } else {
                    target_rpm = crank_target_rpm(left, since_pulse_[i]);
                    crank_drive = true;
                }
            } else if (drive && manual_ && !prefill_active) {
                // kézi adagolás: a kezelő által léptetett állandó fordulat, a sebességtől függetlenül
                target_rpm = manual_pct_ / 100.0f * S.motor_max_rpm;
            } else if (drive && kg_rev > 0.0f) {
                target_rpm = m.target_rate * v_eff * m.width_m / 600.0f / kg_rev;
            }
            const MotorOutput mo = motor_[i].step(S, dt, target_rpm, m.rpm, keya_drive(S));
            JamCommand jc;
            if (exists) {
                jc = jam_[i].step(jam_config(), dt, target_rpm > 0.5f, motor_[i].running_for(), mo.pwm_pct, m.rpm,
                                  target_rpm, mp.count, since_pulse_[i], outputs_.motor_rev[i]);
            } else {
                jam_[i].release();
            }
            float pwm_out = mo.pwm_pct;
            if (jc.override) {
                motor_[i].pause();
                pwm_out = jc.pwm;
            }
            rev_req_[i] = jc.override && jc.reverse;
            alarms_.set(METER_JAM[i], jc.alarm);
            outputs_.motor_pwm_pct[i] = exists ? pwm_out : 0.0f;
            outputs_.clutch_drive[i] = false;
            m.running = exists && !jc.alarm && !rev_req_[i] && (target_rpm > 0.0f || pwm_out > 0.5f);
            if (exists) update_load(i, i, mo, target_rpm, dt, jc.override);
            // eltérés figyelés (felfutás után)
            const bool dev = target_rpm > 0.5f && !crank_this && !manual_ && !jam_[i].busy() &&
                             motor_[i].running_for() > 3.0f &&
                             (std::fabs(mo.error_pct) > S.rate_tol_pct || mo.saturated);
            rate_dev_timer_[i] = dev ? rate_dev_timer_[i] + dt : 0.0f;
            alarms_.set(METER_RATE[i], rate_dev_timer_[i] >= 5.0f);
            persistent_.motor_integral[i] = motor_[i].integral();
        } else {
            motor_[i].reset();
            outputs_.motor_pwm_pct[i] = 0.0f;
            // a kuplungot alapból csak a szakaszolás / a gombok kapcsolják (kiemelt gépnél úgysem forog)
            outputs_.clutch_drive[i] = exists && master && meter_on[i] && (S.clutch_lift == 0 ? work_ok : true);
            m.running = outputs_.clutch_drive[i] && moving && work_ok;
            alarms_.set(METER_RATE[i], false);
            alarms_.set(METER_JAM[i], false);
            rev_req_[i] = false;
            m.load_pct = -1.0f;
            rate_dev_timer_[i] = 0.0f;
        }
        m.target_rpm = target_rpm;
        m.pwm_pct = outputs_.motor_pwm_pct[i];
        m.since_pulse_s = since_pulse_[i];

        // "nem forog" figyelés: vetés közben, felfutás után
        const bool jam_busy = elec && jam_[shared ? 0 : i].busy();
        const bool expect =
            exists && !crank_this && !jam_busy && (elec ? (drive && target_rpm > 0.5f) : (drive && moving));
        meter_run_time_[i] = expect ? meter_run_time_[i] + dt : 0.0f;
        const bool stopped = expect && meter_run_time_[i] > 1.0f && since_pulse_[i] >= S.meter_timeout_s;
        alarms_.set(METER_STOPPED[i], stopped);

        // mennyiség elszámolása
        m.kg_per_min = m.rpm * kg_rev;
        const bool counting = exists && !crank_this && !jam_busy &&
                              (shared ? (drive && outputs_.clutch_drive[i]) : elec ? drive : outputs_.clutch_drive[i]);
        if (counting && revs > 0.0f) {
            const double kg = static_cast<double>(revs) * kg_rev;
            persistent_.day.kg[i] += kg;
            persistent_.total.kg[i] += kg;
            const int tn = tank_fill_count(S);
            if (tn > 0) {   // tájékoztató tartálytöltet
                float &t = persistent_.tank_kg[tn == 2 ? i : 0];
                t = std::max(0.0f, t - static_cast<float>(kg));
            }
        }
        const float area_rate = sp.kmh * m.width_m / 600.0f; // ha/perc
        m.actual_rate = (m.running && moving && area_rate > 0.0f) ? m.kg_per_min / area_rate : 0.0f;
        const bool sowing_now = exists && m.running && moving;
        if (sowing_now) any_running = true;
        if (sowing_now && S.meter_layout == 0 && n_met == 2) sown_w += m.width_m;

        if (!exists) m.view = MeterView::Idle;
        else if (alarms_.active(METER_STOPPED[i]) || alarms_.active(METER_RATE[i])) m.view = MeterView::Alarm;
        else if (!meter_on[i]) m.view = MeterView::ShutDown;
        else if (m.running && (moving || prefill_active || crank_this)) m.view = MeterView::Work;
        else m.view = master ? MeterView::Ready : MeterView::Idle;
    }
    crank_.motor_running = crank_drive;
    // motorirány (holtidővel): egyelőre mindig előre; a visszafordítás a beszorulás-kezelésből jön
    for (int i = 0; i < MAX_METERS; ++i) drive_motor(i, outputs_.motor_pwm_pct[i], rev_req_[i], dt);
    for (int i = 0; i < MAX_METERS; ++i) {
        const bool used = keya_drive(S) && i < (shared ? 1 : n_met);
        alarms_.set(MOTOR_FAULT[i], used && in.motor_fault[i]);
    }
    for (int i = 0; i < MAX_METERS; ++i) {
        // a beszorulás-kezelés / próba után 1 s-ig a kifutó motor impulzusai sem számítanak
        jam_quiet_s_[i] = jam_[i].busy() ? 1.0f : (jam_quiet_s_[i] > 0.0f ? jam_quiet_s_[i] - dt : 0.0f);
        auto &jv = st.jam[i];
        jv.phase = jam_[i].phase();
        jv.tries = jam_[i].tries_used();
        jv.jams = jam_[i].jams();
        jv.recoveries = jam_[i].recoveries();
        jv.last = jam_[i].last();
        jv.message = jam_[i].message();
    }

    // --- leforgatás visszajelzés (munkalámpa, hangjelző), cél elérése
    {
        const double target = chart::turns(crank_.turn_option, settings_.crank_turns_10);
        crank_.target_reached = crank_.counted_revs > 0.0f && crank_effective_revs() >= target - 0.01;
        if (crank_.target_reached && !crank_last_reached_) {
            if (crank_.session) {
                crank_beep_s_ = 1.5f;
                crank_blink_s_ = 0.0f;   // a "kész" jelzés innen indul
                say(tr("Leforgatás kész – mérd le a vetőmagot"));
            }
            if (S.crank_autostop) crank_.hold = false;
        }
        crank_last_reached_ = crank_.target_reached;
        const int whole = static_cast<int>(crank_.counted_revs);
        if (crank_.session && whole > crank_last_whole_) {
            crank_flash_s_ = 0.15f;   // rövid villanás: lassú tekerésnél se tűnjön villogásnak
            if (crank_beep_s_ <= 0.0f) crank_beep_s_ = 0.08f;
        }
        crank_last_whole_ = whole;
        crank_idle_s_ += dt;
        if (crank_.session && (crank_idle_s_ > 600.0f || (run_cond && moving && crank_idle_s_ > 3.0f) ||
                               (elec && master_)))
            crank_.session = false;
        crank_flash_s_ = crank_flash_s_ > 0.0f ? crank_flash_s_ - dt : 0.0f;
        crank_beep_s_ = crank_beep_s_ > 0.0f ? crank_beep_s_ - dt : 0.0f;
        if (crank_blink_s_ < 1000.0f) crank_blink_s_ += dt;
    }
    if (any_running && (n_met == 1 || S.meter_layout == 1)) sown_w = S.width_m;

    // --- turbina
    const float fan_hz = fan_rate_.update(dt, in.fan, 2.0f);
    const float fan_rpm = S.fan_ppr > 0 ? fan_hz * 60.0f / static_cast<float>(S.fan_ppr) : 0.0f;
    const bool fan_watch = S.work_sw != 0 ? (work_down_ && moving) : (moving && master);
    fan_low_timer_ = (fan_watch && S.fan_min_rpm > 0 && fan_rpm < static_cast<float>(S.fan_min_rpm))
                         ? fan_low_timer_ + dt : 0.0f;
    fan_high_timer_ = (fan_watch && S.fan_max_rpm > 0 && fan_rpm > static_cast<float>(S.fan_max_rpm))
                          ? fan_high_timer_ + dt : 0.0f;
    alarms_.set(AlarmId::FanLow, fan_low_timer_ >= S.fan_delay_s && fan_watch);
    alarms_.set(AlarmId::FanHigh, fan_high_timer_ >= S.fan_delay_s && fan_watch);

    // --- nyomás
    st.pressure_ok = false;
    if (S.pressure_enable) {
        if (in.pressure_v >= 0.0f) {
            pressure_filtered_ = pressure_filtered_ < 0.0f ? in.pressure_v
                                                           : pressure_filtered_ + (in.pressure_v - pressure_filtered_) *
                                                                                      dt / (0.3f + dt);
            float vmin = 0.0f, vmax = 5.0f;
            pressure_signal_range(S.pressure_signal, vmin, vmax);
            const float vs = pressure_filtered_ * S.pressure_divider;
            pressure_raw_bar_ = (vs - vmin) / (vmax - vmin) * S.pressure_range_bar;
            const bool fault = (vmin >= 0.4f && vs < vmin - 0.3f) || vs > vmax + 0.3f;
            st.pressure_ok = !fault;
            st.pressure_v = vs;
            st.pressure_bar = maxf(0.0f, pressure_raw_bar_ * S.pressure_cal + S.pressure_zero_bar);
            alarms_.set(AlarmId::PressureSensor, fault);
        } else {
            alarms_.set(AlarmId::PressureSensor, true);
        }
    } else {
        alarms_.set(AlarmId::PressureSensor, false);
        pressure_filtered_ = -1.0f;
    }

    // --- olajhőmérséklet, hűtőventilátor
    bool temp_any = false;
    float temp_max = -1000.0f;
    for (int i = 0; i < 2; ++i) {
        st.temp_ok[i] = S.temp_enable && in.temp_c[i] > -100.0f && in.temp_c[i] < 200.0f;
        st.temp_c[i] = st.temp_ok[i] ? in.temp_c[i] : 0.0f;
        if (st.temp_ok[i]) {
            temp_any = true;
            temp_max = maxf(temp_max, in.temp_c[i]);
        }
    }
    if (S.temp_enable) {
        float ctrl = -1000.0f;
        if (S.cooler_src == 0) ctrl = st.temp_ok[0] ? st.temp_c[0] : (st.temp_ok[1] ? st.temp_c[1] : -1000.0f);
        else if (S.cooler_src == 1) ctrl = st.temp_ok[1] ? st.temp_c[1] : (st.temp_ok[0] ? st.temp_c[0] : -1000.0f);
        else ctrl = temp_max;
        if (persistent_.cooler_manual) {
            cooler_on_ = cooler_manual_on_;
        } else if (ctrl < -900.0f) {
            cooler_on_ = true; // nincs hőmérő: biztonságból hűt
        } else if (ctrl >= S.cooler_on_c) {
            cooler_on_ = true;
        } else if (ctrl <= S.cooler_off_c) {
            cooler_on_ = false;
        }
        // visszafúvás: leállás → irányváltó relé → ventilátor vissza → leállás → relé vissza
        if (!S.rev_enable) rev_ = RevState::Idle;
        rev_timer_ += dt;
        switch (rev_) {
        case RevState::Idle:
            if (S.rev_enable && S.rev_interval_min > 0 && cooler_on_) {
                rev_since_s_ += dt;
                if (rev_since_s_ >= static_cast<float>(S.rev_interval_min) * 60.0f) {
                    rev_ = RevState::StopBefore;
                    rev_timer_ = 0.0f;
                }
            }
            break;
        case RevState::StopBefore:
            if (rev_timer_ >= S.rev_pause_s) {
                rev_ = RevState::Reverse;
                rev_timer_ = 0.0f;
            }
            break;
        case RevState::Reverse:
            if (rev_timer_ >= S.rev_time_s + 0.5f) {
                rev_ = RevState::StopAfter;
                rev_timer_ = 0.0f;
            }
            break;
        case RevState::StopAfter:
            if (rev_timer_ >= S.rev_pause_s) {
                rev_ = RevState::Idle;
                rev_timer_ = 0.0f;
                rev_since_s_ = 0.0f;
            }
            break;
        }
        alarms_.set(AlarmId::TempSensor, !st.temp_ok[0] || !st.temp_ok[1]);
        alarms_.set(AlarmId::OilHot, S.temp_alarm_c > 0.0f && temp_any && temp_max >= S.temp_alarm_c);
    } else {
        cooler_on_ = false;
        rev_ = RevState::Idle;
        alarms_.set(AlarmId::TempSensor, false);
        alarms_.set(AlarmId::OilHot, false);
    }

    // --- mérleg
    if (S.scale_enable) {
        if (in.scale_valid) {
            scale_filtered_ = scale_has_ ? scale_filtered_ + (in.scale_raw - scale_filtered_) * dt / (0.5f + dt)
                                         : in.scale_raw;
            // nagy ugrásnál (rátétel) gyorsabban kövessen
            if (std::fabs(in.scale_raw - scale_filtered_) > S.scale_factor * 2.0f) scale_filtered_ = in.scale_raw;
            scale_has_ = true;
            scale_timeout_ = 0.0f;
        } else {
            scale_timeout_ += dt;
        }
        if (scale_timeout_ > 3.0f) scale_has_ = false;
        st.scale.valid = scale_has_;
        st.scale.raw = scale_filtered_;
        st.scale.net_kg = scale_has_ && S.scale_factor > 0.0f ? (scale_filtered_ - S.scale_offset) / S.scale_factor : 0.0f;
        st.scale.overload = scale_has_ && st.scale.net_kg > S.scale_capacity_kg * 1.05f;
        alarms_.set(AlarmId::ScaleSensor, !scale_has_);
    } else {
        st.scale = ScaleState{};
        scale_has_ = false;
        alarms_.set(AlarmId::ScaleSensor, false);
    }

    // --- tartálymérleg (csak tájékoztató, nem riaszt): álló gépnél 1 s-os, menet közben 8 s-os szűrés
    if (S.tscale_enable) {
        const float factor = S.tscale_factor > 1.0f ? S.tscale_factor : 1.0f;
        tscale_still_s_ = status_.moving ? 0.0f : tscale_still_s_ + dt;
        if (in.tscale_valid) {
            const float tau = status_.moving ? 8.0f : 1.0f;
            if (!tscale_has_) {
                tscale_filtered_ = in.tscale_raw;
                tscale_dev_ = 0.0f;
            } else {
                tscale_filtered_ += (in.tscale_raw - tscale_filtered_) * dt / (tau + dt);
                // álló gépnél tankolás / ürítés: nagy ugrásnál (> 20 kg) gyorsabban kövessen
                if (!status_.moving && std::fabs(in.tscale_raw - tscale_filtered_) > factor * 20.0f)
                    tscale_filtered_ += (in.tscale_raw - tscale_filtered_) * 0.5f;
            }
            tscale_dev_ += (std::fabs(in.tscale_raw - tscale_filtered_) / factor - tscale_dev_) * dt / (1.0f + dt);
            tscale_has_ = true;
            tscale_timeout_ = 0.0f;
        } else {
            tscale_timeout_ += dt;
        }
        if (tscale_timeout_ > 3.0f) tscale_has_ = false;
        st.tscale.valid = tscale_has_;
        st.tscale.raw = tscale_filtered_;
        st.tscale.net_kg = tscale_has_ ? (tscale_filtered_ - S.tscale_offset) / factor : 0.0f;
        if (!tscale_has_) st.tscale.quality = TankScaleQuality::NoData;
        else if (status_.moving) st.tscale.quality = TankScaleQuality::Moving;
        else if (tscale_still_s_ >= 2.0f && tscale_dev_ < 2.0f) st.tscale.quality = TankScaleQuality::Stable;
        else st.tscale.quality = TankScaleQuality::Settling;
    } else {
        st.tscale = TankScaleState{};
        tscale_has_ = false;
    }

    // --- egyéb riasztások
    for (int i = 0; i < 2; ++i) alarms_.set(HOPPER_EMPTY[i], i < n_tank && hopper_empty_[i]);
    alarms_.set(AlarmId::NoSpeed, (elec ? master_ : work_down_) && !sp.valid);
    alarms_.set(AlarmId::SpeedFallback, sp.fallback && (elec ? master_ : work_down_));
    alarms_.set(AlarmId::SpeedMismatch, slip_alarm_);
    alarms_.set(AlarmId::AogLost, S.sec_src == 2 && S.aog_enable && sec_auto_ && !in.aog.connected);
    const bool wheel_used = S.speed_src == 0 || sp.used == SpeedSource::Wheel;
    alarms_.set(AlarmId::WheelNotCalibrated, wheel_used && S.wheel_ppm == PARAMS[P_wheel_ppm].def);
    alarms_.set(AlarmId::SimulationActive, S.sim_inputs || S.sim_wheel || S.speed_src == 3);
    alarms_.set(AlarmId::TcLost, S.sec_src == 1 && S.tc_enable && S.tc_sec && sec_auto_ && !in.tc_connected);
    alarms_.tick(dt, static_cast<float>(S.realarm_s));

    // --- elszámolás
    const double dist = sp.valid ? static_cast<double>(sp.kmh) / 3.6 * dt : 0.0;
    persistent_.day.distance_m += dist;
    persistent_.total.distance_m += dist;
    const bool sowing = master && work_ok && moving && sown_w > 0.0f;
    if (sowing) {
        persistent_.day.area_m2 += dist * sown_w;
        persistent_.total.area_m2 += dist * sown_w;
        persistent_.day.work_time_s += dt;
        persistent_.total.work_time_s += dt;
    }
    persist_timer_ += dt;
    if (persist_timer_ >= 30.0f && (sowing || dist > 0.0)) {
        persist_timer_ = 0.0f;
        persistent_dirty = true;
    }

    // --- kimenetek (fizikai szint)
    for (int i = 0; i < MAX_METERS; ++i) {
        const bool clutched = !elec || shared;   // talajhajtás vagy egy motor + kuplungok
        const bool energized =
            !clutched ? false : (S.clutch_mode == 0 ? outputs_.clutch_drive[i] : !outputs_.clutch_drive[i]);
        outputs_.clutch_level[i] = energized != invert;
    }
    // leforgatás közben a munkalámpa fordulatonként felvillan (bekapcsolt lámpánál kialszik), a célnál villog
    const bool crank_signal = S.crank_lamp && S.lights_enable && crank_.session;
    // kész: 5 s gyors villogás (5 Hz – kézzel ilyen gyorsan nem lehet tekerni), utána folyamatos fény a mentésig
    const bool done_flash = crank_blink_s_ >= 5.0f || std::fmod(crank_blink_s_, 0.2f) < 0.1f;
    const bool flash = crank_signal && (crank_.target_reached ? done_flash : crank_flash_s_ > 0.0f);
    for (int i = 0; i < 2; ++i) outputs_.lamp_level[i] = ((S.lights_enable && lamp_[i]) != flash) != invert;
    outputs_.valve_level = (S.valve_enable && valve_) != invert;
    const bool rev_on = S.temp_enable && rev_ != RevState::Idle;
    const bool fan_on = S.temp_enable && (rev_on ? (rev_ == RevState::Reverse && rev_timer_ >= 0.5f) : cooler_on_);
    outputs_.cooler_level = fan_on != invert;
    outputs_.cooler_rev_level = (rev_on && rev_ != RevState::StopBefore) != invert;
    outputs_.buzzer = crank_.session && crank_beep_s_ > 0.0f;

    // --- állapot
    st.speed_kmh = sp.kmh;
    st.speed_src = sp.used;
    st.speed_valid = sp.valid;
    st.speed_fallback = sp.fallback;
    st.wheel_hz = wheel_hz;
    st.moving = moving;
    st.work_down = work_down_;
    st.work_contact = in.work_contact;
    st.master = master;
    st.ground_drive = !elec;
    st.wheel_kmh = wheel_kmh;
    st.ref_kmh = ref_kmh;
    st.slip_pct = slip;
    st.sec_src = S.sec_src;
    st.sec_auto_req = sec_auto_;
    st.aog_section_auto = aog_auto;
    st.sec_auto = tc_auto || aog_auto;
    st.aog_connected = in.aog.connected;
    st.aog_sections = in.aog.sections;
    st.aog_kmh = (in.isobus.aog.valid && in.isobus.aog.age_ms <= static_cast<std::uint32_t>(S.speed_timeout_ms))
                     ? in.isobus.aog.kmh
                     : -1.0f;
    st.crank_button = in.crank_button;
    st.meter_count = n_met;
    st.section_count = n_sec;
    st.tank_count = n_tank;
    st.tank_fill = S.tank_fill;
    st.tank_fill_n = tank_fill_count(S);
    for (int i = 0; i < 2; ++i) {
        const bool used = i < st.tank_fill_n;
        st.tank_kg[i] = used ? persistent_.tank_kg[i] : 0.0f;
        st.tank_pct[i] = used && persistent_.tank_ref_kg[i] > 0.5f
                             ? std::min(100.0f, 100.0f * persistent_.tank_kg[i] / persistent_.tank_ref_kg[i])
                             : 0.0f;
    }
    for (int i = 0; i < MAX_SECTIONS; ++i) {
        st.section_on[i] = section_on[i] && master && work_ok;
        st.tc_setpoint[i] = tc_setpoint_[i];
    }
    st.tc_section_auto = tc_auto;
    st.sown_width_m = sowing ? sown_w : 0.0f;
    st.rate_offset_pct = offset_pct;
    st.manual = manual_;
    st.manual_pct = manual_pct_;
    st.tc_rate = use_tc_rate;
    st.prefill = prefill_;
    st.prefill_left_s = prefill_active ? (prefill_timer_ > 0.0f ? prefill_timer_ : 0.0f) : 0.0f;
    st.fan_rpm = fan_rpm;
    for (int i = 0; i < 2; ++i) {
        st.hopper_empty[i] = i < n_tank && hopper_empty_[i];
        st.hopper_contact[i] = in.hopper_contact[i];
        st.lamp[i] = S.lights_enable && lamp_[i];
    }
    st.valve_marker = S.valve_enable && valve_;
    st.cooler_on = fan_on;
    st.cooler_rev = rev_;
    {
        float left = 0.0f;
        if (rev_ == RevState::StopBefore || rev_ == RevState::StopAfter) left = S.rev_pause_s - rev_timer_;
        else if (rev_ == RevState::Reverse) left = S.rev_time_s + 0.5f - rev_timer_;
        st.cooler_rev_left_s = left > 0.0f ? left : 0.0f;
        st.cooler_rev_next_s = (S.temp_enable && S.rev_enable && S.rev_interval_min > 0 && rev_ == RevState::Idle)
                                   ? maxf(0.0f, static_cast<float>(S.rev_interval_min) * 60.0f - rev_since_s_)
                                   : -1.0f;
    }
    st.cooler_manual = persistent_.cooler_manual != 0;
    st.wheel_cal = wheel_cal_;
    st.wheel_cal_ok = wheel_cal_.compute(st.wheel_cal_ppm, &st.wheel_cal_error);
    update_crank_result();
    st.crank = crank_;
    st.crank_result = crank_result_;
    st.tune_phase = tuner_.phase();
    st.tune_meter = tuner_.meter();
    st.tune_pwm = tuner_.active() ? tuner_.pwm() : 0.0f;
    st.tune_progress = tuner_.progress_pct();
    st.tune_elapsed_s = tuner_.elapsed_s();
    st.tune_message = tuner_.message();
    st.tune = tuner_.result();
    st.tc_connected = in.tc_connected;
    st.alarms_active = alarms_.active_mask();
    st.alarms_unacked = alarms_.unacked_mask();
    st.top_alarm = alarms_.top_unacked_alarm();
    st.uptime_s = static_cast<std::uint32_t>(uptime_s_);
    st.message = message_;
    st.message_seq = message_seq_;

    bool meter_alarm = false;
    for (int i = 0; i < n_met; ++i)
        meter_alarm |= alarms_.active(METER_STOPPED[i]) || alarms_.active(METER_RATE[i]);
    if (prefill_active) st.state = SowState::Prefill;
    else if (!master) st.state = SowState::Off;
    else if (S.work_sw != 0 && !work_down_) st.state = SowState::Raised;
    else if (!moving) st.state = SowState::Standing;
    else if (meter_alarm || alarms_.active(AlarmId::FanLow)) st.state = SowState::Alarm;
    else st.state = SowState::Sowing;
}

// --- JSON ---------------------------------------------------------------------------------------------
std::string Seeder::status_json() const {
    const Status &st = status_;
    std::string o;
    o.reserve(3072);
    o += '{';
    append_kv(o, "speed", st.speed_kmh, 2);
    append_kv(o, "speed_src", speed_source_label(st.speed_src));
    append_kv(o, "speed_valid", st.speed_valid);
    append_kv(o, "speed_fallback", st.speed_fallback);
    append_kv(o, "wheel_hz", st.wheel_hz, 2);
    append_kv(o, "moving", st.moving);
    append_kv(o, "work_down", st.work_down);
    append_kv(o, "work_contact", st.work_contact);
    append_kv(o, "master", st.master);
    append_kv(o, "state", sow_state_label(st.state));
    append_kv(o, "state_id", static_cast<double>(st.state), 0);
    append_kv(o, "meters", static_cast<double>(st.meter_count), 0);
    append_kv(o, "sections", static_cast<double>(st.section_count), 0);
    append_kv(o, "tanks", static_cast<double>(st.tank_count), 0);
    append_kv(o, "tank_fill", static_cast<double>(st.tank_fill), 0);
    append_kv(o, "tank_fill_n", static_cast<double>(st.tank_fill_n), 0);
    o += "\"tank_kg\":[" + std::to_string(std::lround(st.tank_kg[0])) + "," + std::to_string(std::lround(st.tank_kg[1])) +
         "],\"tank_pct\":[" + std::to_string(std::lround(st.tank_pct[0])) + "," + std::to_string(std::lround(st.tank_pct[1])) + "],";
    append_kv(o, "electric", electric_drive(settings_));
    o += "\"meter\":[";
    for (int i = 0; i < MAX_METERS; ++i) {
        const MeterStatus &m = st.meter[i];
        if (i) o += ',';
        o += '{';
        append_kv(o, "enabled", m.enabled);
        append_kv(o, "section_on", m.section_on);
        append_kv(o, "running", m.running);
        append_kv(o, "rpm", m.rpm, 2);
        append_kv(o, "target_rpm", m.target_rpm, 2);
        append_kv(o, "pwm", m.pwm_pct, 1);
        append_kv(o, "target_rate", m.target_rate, 1);
        append_kv(o, "actual_rate", m.actual_rate, 1);
        append_kv(o, "kg_min", m.kg_per_min, 3);
        append_kv(o, "width", m.width_m, 2);
        append_kv(o, "since_pulse", m.since_pulse_s, 1);
        append_kv(o, "load", m.load_pct, 0);
        append_kv(o, "crop", static_cast<double>(m.crop), 0);
        append_kv(o, "dir_rev", outputs_.motor_rev[i]);
        append_kv(o, "view", static_cast<double>(m.view), 0);
        append_kv(o, "clutch", outputs_.clutch_drive[i]);
        o.back() = '}';
    }
    o += "],";
    o += "\"section_on\":[";
    o += st.section_on[0] ? "true," : "false,";
    o += st.section_on[1] ? "true" : "false";
    o += "],\"tc_setpoint\":[";
    o += st.tc_setpoint[0] ? "true," : "false,";
    o += st.tc_setpoint[1] ? "true" : "false";
    o += "],";
    append_kv(o, "sec_auto", st.sec_auto);
    append_kv(o, "sec_auto_req", st.sec_auto_req);
    append_kv(o, "tc_sec_auto", st.tc_section_auto);
    append_kv(o, "aog_sec_auto", st.aog_section_auto);
    append_kv(o, "sec_src", static_cast<double>(st.sec_src), 0);
    append_kv(o, "aog", st.aog_connected);
    append_kv(o, "aog_sections", static_cast<double>(st.aog_sections), 0);
    append_kv(o, "aog_kmh", st.aog_kmh, 1);
    append_kv(o, "ground", st.ground_drive);
    append_kv(o, "wheel_kmh", st.wheel_kmh, 2);
    append_kv(o, "ref_kmh", st.ref_kmh, 2);
    append_kv(o, "slip", st.slip_pct, 1);
    append_kv(o, "crank_button", st.crank_button);
    append_kv(o, "sown_w", st.sown_width_m, 2);
    append_kv(o, "rate_offset", st.rate_offset_pct, 0);
    append_kv(o, "manual", st.manual);
    append_kv(o, "manual_pct", st.manual_pct, 0);
    append_kv(o, "tc_rate", st.tc_rate);
    append_kv(o, "prefill", prefill_label(st.prefill));
    append_kv(o, "prefill_id", static_cast<double>(st.prefill), 0);
    append_kv(o, "prefill_left", st.prefill_left_s, 1);
    append_kv(o, "fan_rpm", st.fan_rpm, 0);
    o += "\"hopper_empty\":[";
    o += st.hopper_empty[0] ? "true," : "false,";
    o += st.hopper_empty[1] ? "true" : "false";
    o += "],\"hopper_contact\":[";
    o += st.hopper_contact[0] ? "true," : "false,";
    o += st.hopper_contact[1] ? "true" : "false";
    o += "],\"lamp\":[";
    o += st.lamp[0] ? "true," : "false,";
    o += st.lamp[1] ? "true" : "false";
    o += "],";
    append_kv(o, "valve_marker", st.valve_marker);
    append_kv(o, "pressure_ok", st.pressure_ok);
    append_kv(o, "pressure_bar", st.pressure_bar, 1);
    append_kv(o, "pressure_v", st.pressure_v, 3);
    o += "\"temp\":[";
    char tb[64];
    std::snprintf(tb, sizeof(tb), "%s,%s", st.temp_ok[0] ? std::to_string(st.temp_c[0]).c_str() : "null",
                  st.temp_ok[1] ? std::to_string(st.temp_c[1]).c_str() : "null");
    o += tb;
    o += "],";
    append_kv(o, "cooler_on", st.cooler_on);
    append_kv(o, "cooler_manual", st.cooler_manual);
    append_kv(o, "cooler_rev", rev_label(st.cooler_rev));
    append_kv(o, "cooler_rev_id", static_cast<double>(st.cooler_rev), 0);
    append_kv(o, "cooler_rev_left", st.cooler_rev_left_s, 0);
    append_kv(o, "cooler_rev_next", st.cooler_rev_next_s, 0);
    o += "\"scale\":{";
    append_kv(o, "valid", st.scale.valid);
    append_kv(o, "raw", st.scale.raw, 0);
    append_kv(o, "kg", st.scale.net_kg, 3);
    append_kv(o, "overload", st.scale.overload);
    o.back() = '}';
    o += ',';
    o += "\"tscale\":{";
    append_kv(o, "valid", st.tscale.valid);
    append_kv(o, "raw", st.tscale.raw, 0);
    append_kv(o, "kg", st.tscale.net_kg, 1);
    append_kv(o, "quality", static_cast<double>(st.tscale.quality), 0);
    o.back() = '}';
    o += ',';
    static const char *const cal_states[] = {"Idle", "Running", "Stopped"};
    o += "\"jam\":[";
    for (int i = 0; i < MAX_METERS; ++i) {
        const auto &j = st.jam[i];
        o += '{';
        append_kv(o, "phase", static_cast<double>(j.phase), 0);
        append_kv(o, "label", jam_phase_label(j.phase));
        append_kv(o, "latched", j.phase == JamPhase::Latched);
        append_kv(o, "testing", j.phase >= JamPhase::TestFwd);
        append_kv(o, "tries", static_cast<double>(j.tries), 0);
        append_kv(o, "jams", static_cast<double>(j.jams), 0);
        append_kv(o, "recoveries", static_cast<double>(j.recoveries), 0);
        append_kv(o, "message", j.message);
        append_kv(o, "last_valid", j.last.valid);
        append_kv(o, "last_pulses", static_cast<double>(j.last.pulses), 0);
        append_kv(o, "last_deg", j.last.degrees, 1);
        append_kv(o, "last_ms", j.last.duration_s * 1000.0f, 0);
        append_kv(o, "last_pwm", j.last.pwm, 0);
        o.back() = '}';
        o += i + 1 < MAX_METERS ? "," : "";
    }
    o += "],";
    o += "\"tune\":{";
    {
        const TuneResult &t = st.tune;
        append_kv(o, "phase", static_cast<double>(st.tune_phase), 0);
        append_kv(o, "label", tune_phase_label(st.tune_phase));
        append_kv(o, "active", st.tune_phase == TunePhase::StartUp || st.tune_phase == TunePhase::StopDown ||
                                   st.tune_phase == TunePhase::Points);
        append_kv(o, "meter", static_cast<double>(st.tune_meter), 0);
        append_kv(o, "pwm", st.tune_pwm, 1);
        append_kv(o, "progress", static_cast<double>(st.tune_progress), 0);
        append_kv(o, "elapsed", st.tune_elapsed_s, 0);
        append_kv(o, "message", st.tune_message);
        append_kv(o, "valid", t.valid);
        append_kv(o, "start_pwm", t.start_pwm, 1);
        append_kv(o, "stop_pwm", t.stop_pwm, 1);
        append_kv(o, "max_rpm", t.max_rpm, 1);
        append_kv(o, "tau", t.tau_s, 2);
        append_kv(o, "linearity", t.linearity_pct, 1);
        append_kv(o, "pwm_min", t.pwm_min, 1);
        append_kv(o, "gain", static_cast<double>(t.gain), 0);
        o += "\"points\":[";
        for (int i = 0; i < t.points; ++i) {
            char pb[48];
            std::snprintf(pb, sizeof(pb), "%s[%.0f,%.1f]", i ? "," : "", static_cast<double>(t.pwm[i]),
                          static_cast<double>(t.rpm[i]));
            o += pb;
        }
        o += "],";
        // a jelenlegi beállítások (összehasonlításhoz)
        append_kv(o, "cur_max_rpm", settings_.motor_max_rpm, 1);
        append_kv(o, "cur_pwm_min", settings_.pwm_min_pct, 1);
        append_kv(o, "cur_gain", static_cast<double>(settings_.reg_gain), 0);
        o.back() = '}';
        o += ',';
    }
    o += "\"wheel_cal\":{";
    append_kv(o, "state", cal_states[static_cast<int>(st.wheel_cal.state)]);
    append_kv(o, "pulses", static_cast<double>(st.wheel_cal.pulses), 0);
    append_kv(o, "distance", st.wheel_cal.distance_m, 1);
    append_kv(o, "ppm", st.wheel_cal_ppm, 1);
    append_kv(o, "ok", st.wheel_cal_ok);
    append_kv(o, "error", st.wheel_cal_error);
    o.back() = '}';
    o += ",\"crank\":{";
    const auto &c = st.crank;
    const auto &r = st.crank_result;
    append_kv(o, "meter", static_cast<double>(c.meter), 0);
    append_kv(o, "crop", static_cast<double>(c.crop), 0);
    append_kv(o, "crop_name", tr(chart::crop_name(c.crop)));
    append_kv(o, "turn_option", static_cast<double>(c.turn_option), 0);
    append_kv(o, "turns", chart::turns(c.turn_option, settings_.crank_turns_10), 1);
    append_kv(o, "wanted", rate_setting(settings_, c.meter), 1);
    append_kv(o, "test_scale", c.test_scale, 1);
    append_kv(o, "measured", c.measured_kg, 3);
    append_kv(o, "hectares", c.hectares, 2);
    append_kv(o, "motor_running", c.motor_running);
    append_kv(o, "motor_revs", c.counted_revs, 2);
    append_kv(o, "counted_revs", c.counted_revs, 2);
    append_kv(o, "effective_revs", crank_effective_revs(), 2);
    append_kv(o, "hold", c.hold);
    append_kv(o, "armed", c.armed);
    append_kv(o, "session", c.session);
    append_kv(o, "target_reached", c.target_reached);
    append_kv(o, "autostop", settings_.crank_autostop != 0);
    o += "\"weights\":[";
    for (int i = 0; i < c.weight_count; ++i) {
        char wb[24];
        std::snprintf(wb, sizeof(wb), "%s%.3f", i ? "," : "", static_cast<double>(c.weights[i]));
        o += wb;
    }
    o += "],";
    append_kv(o, "scale", r.scale, 1);
    append_kv(o, "setup", tr(chart::setup_text(r)));
    append_kv(o, "expected_kg", r.expected_kg, 3);
    append_kv(o, "corrected_valid", r.corrected_valid);
    append_kv(o, "corrected_scale", r.corrected_scale, 1);
    append_kv(o, "actual_rate", r.actual_rate, 1);
    append_kv(o, "kg_per_rev", r.kg_per_rev, 4);
    append_kv(o, "seed_kg", r.seed_kg, 0);
    append_kv(o, "note", chart::note_text(chart::note(r, c.measured_kg > 0)));
    o.back() = '}';
    o += ',';
    append_totals(o, "day", persistent_.day);
    append_totals(o, "total", persistent_.total);
    append_kv(o, "clutch_level", outputs_.clutch_level[0]);
    append_kv(o, "clutch2_level", outputs_.clutch_level[1]);
    append_kv(o, "lamp1_level", outputs_.lamp_level[0]);
    append_kv(o, "lamp2_level", outputs_.lamp_level[1]);
    append_kv(o, "valve_level", outputs_.valve_level);
    append_kv(o, "cooler_level", outputs_.cooler_level);
    append_kv(o, "cooler_rev_level", outputs_.cooler_rev_level);
    append_kv(o, "buzzer", outputs_.buzzer);
    append_kv(o, "pwm1", outputs_.motor_pwm_pct[0], 1);
    append_kv(o, "pwm2", outputs_.motor_pwm_pct[1], 1);
    append_kv(o, "tc", st.tc_connected);
    append_kv(o, "alarms", static_cast<double>(st.alarms_active), 0);
    append_kv(o, "alarms_new", static_cast<double>(st.alarms_unacked), 0);
    o += "\"alarm_list\":[";
    bool first = true;
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(AlarmId::COUNT); ++i) {
        if (!((st.alarms_active >> i) & 1u)) continue;
        const AlarmInfo &a = alarm_info(static_cast<AlarmId>(i));
        char buf[220];
        std::snprintf(buf, sizeof(buf), "%s{\"code\":\"%s\",\"text\":\"%s\",\"sev\":%d,\"new\":%s}",
                      first ? "" : ",", a.code, json_escape(tr(a.text)).c_str(), static_cast<int>(a.severity),
                      ((st.alarms_unacked >> i) & 1u) ? "true" : "false");
        o += buf;
        first = false;
    }
    o += "],";
    append_kv(o, "message", st.message);
    append_kv(o, "message_seq", static_cast<double>(st.message_seq), 0);
    append_kv(o, "uptime", static_cast<double>(st.uptime_s), 0);
    o.back() = '}';
    return o;
}

} // namespace seeder
