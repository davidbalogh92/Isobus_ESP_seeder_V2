#include "seeder_implement.hpp"

#include "seeder/i18n.hpp"
#include "seeder/vt_ids.hpp"

#include "isobus/isobus/isobus_standard_data_description_indices.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using seeder::tr;

#ifndef SEEDER_FW_VERSION
#define SEEDER_FW_VERSION "2.7.0"
#endif
#ifndef SEEDER_IDENTITY_NUMBER
#define SEEDER_IDENTITY_NUMBER 0x15EED
#endif
// Gyártókód 0: kizárólag fejlesztési/kísérleti célra (a vetőgép-monitorral a Müller terminál elfogadta).
#ifndef SEEDER_MANUFACTURER_CODE
#define SEEDER_MANUFACTURER_CODE 0
#endif

namespace app {
namespace {
using DDI = isobus::DataDescriptionIndex;
using PDO = isobus::task_controller_object::DeviceProcessDataObject;
using DEO = isobus::task_controller_object::DeviceElementObject;
constexpr std::uint16_t NUL = 0xFFFF;
constexpr std::uint16_t d(DDI x) { return static_cast<std::uint16_t>(x); }

// A saját objektumok a DDOP-ban: az eszköz, a csatlakozó, a vetősor és a szakaszok az alapéi
constexpr std::uint16_t EN_BIN0 = agiso::ddop::FIRST_OWN_ELEMENT;   ///< adagoló: 1000, 1001
enum : std::uint16_t {
    ID_TIME = agiso::ddop::FIRST_OWN_OBJECT, ID_DIST, ID_RX_STATE, ID_OPTYPE,
    ID_U_MIN, ID_U_KM, ID_U_KGHA, ID_U_KG,
    ID_BIN0 = agiso::ddop::FIRST_OWN_OBJECT + 100,   // adagolónként 10 azonosító
};

std::int32_t mm(float meters) { return static_cast<std::int32_t>(std::lround(meters * 1000.0f)); }
// kg/ha → mg/m² (DDI 6/7 egysége): 1 kg/ha = 100 mg/m²
std::int32_t kgha_to_ddi(float kg_ha) { return static_cast<std::int32_t>(std::lround(kg_ha * 100.0f)); }

int bin_of(std::uint16_t element) {
    return element >= EN_BIN0 && element < EN_BIN0 + seeder::MAX_METERS ? element - EN_BIN0 : -1;
}
seeder::Lang lang_of(const std::string &code) { return code == "hu" ? seeder::Lang::Hu : seeder::Lang::En; }
int index_of(const std::string &code) { return code == "hu" ? 0 : 1; }

seeder::IsobusSpeedValue speed_value(const std::optional<agiso::Speed> &s) {
    // az alap csak érvényes, 1,2 s-nál nem régebbi értéket ad (a stack 300 ms után eldobná)
    return s ? seeder::IsobusSpeedValue{true, s->kmh, 0u} : seeder::IsobusSpeedValue{};
}

const char *safe_text(agiso::SafeReason r) {
    switch (r) {
    case agiso::SafeReason::AddressLost: return tr("Nincs ISOBUS cím: a gép leállt");
    case agiso::SafeReason::VtLost: return tr("Megszakadt a terminál kapcsolata: a gép leállt");
    case agiso::SafeReason::StopAll: return tr("ISOBUS STOP gomb: a gép leállt");
    case agiso::SafeReason::ScreenError: return tr("Hibás képernyő a terminálon: a gép leállt");
    default: return nullptr;   // indulás, leállítás: nincs kinek szólni
    }
}
} // namespace

agiso::Connector connector_type_for(int hitch) {
    using C = agiso::Connector;
    switch (hitch) {
    case 1: return C::ThreePointSemiMounted;   // kormányzott vonórúd
    case 2: return C::Drawbar;                 // vonószem
    case 3: return C::HitchHook;               // horog
    case 4: return C::BallType;                // gömbfej
    default: return C::ThreePointMounted;      // függesztett
    }
}

agiso::Geometry make_geometry(const seeder::Settings &s) {
    agiso::Geometry g;
    g.connector = connector_type_for(s.hitch_type);
    const std::int32_t a = mm(s.geo_a_m), b = mm(s.geo_b_m), c = mm(s.geo_c_m);
    if (s.hitch_type == 0) {          // függesztett: DRP = vonópont
        g.boomX_mm = -b;
    } else if (s.hitch_type == 1) {   // kormányzott vonórúd
        g.pivotX_mm = c;
        g.connectorX_mm = a + c;
        g.boomX_mm = c - b;
    } else {                          // vontatott: DRP = tengely, csuklópont = vonópont
        g.connectorX_mm = c;
        g.boomX_mm = c - b;
    }
    g.boomY_mm = mm(s.geo_y_m);
    if (seeder::section_count(s) == 2)
        g.sections = {{mm(seeder::section_width(s, 0)), 0}, {mm(seeder::section_width(s, 1)), 0}};
    else
        g.sections = {{mm(s.width_m), 0}};
    // az AgOpenGPS szakaszolását a mag intézi; a TC-nek csak akkor ajánljuk fel, ha ő a beállított forrás
    g.sectionControl = s.tc_sec && s.sec_src == 1;
    g.turnOnTime_ms = static_cast<std::uint16_t>(s.delay_on_ms);
    g.turnOffTime_ms = static_cast<std::uint16_t>(s.delay_off_ms);
    g.workSwitch = true;   // munkakapcsoló nélkül a haladás számít, lásd read_work_switch()
    return g;
}

SeederImplement::SeederImplement(Shared &shared, AuxN &aux, Hooks hooks)
    : shared_(shared), aux_(aux), hooks_(std::move(hooks)), identity_number_(SEEDER_IDENTITY_NUMBER) {}

void SeederImplement::set_pools(PoolImage hu, PoolImage en) {
    pools_[0] = hu;
    pools_[1] = en;
}

void SeederImplement::set_unit(std::uint32_t identity_number, const std::string &serial, const std::string &hardware) {
    identity_number_ = identity_number & 0x1FFFFFu;   // a NAME-ben 21 bit
    serial_ = serial;
    hardware_ = hardware;
}

seeder::Settings SeederImplement::settings() const {
    std::lock_guard<std::mutex> g(shared_.lock);
    return shared_.core.settings();
}

std::uint32_t SeederImplement::capability_key() const {
    const seeder::Settings s = settings();
    return (seeder::electric_drive(s) ? 1u : 0u) | (s.tc_enable ? 2u : 0u) | (s.tc_geo ? 4u : 0u);
}

std::uint32_t SeederImplement::geometry_key() const {
    const seeder::Settings s = settings();
    return seeder::ddop_relevant_hash(s) ^ static_cast<std::uint32_t>(s.sec_src);
}

// ----------------------------------------------------------------------------- ki ez a gép, és mit tud
agiso::Identity SeederImplement::identity() const {
    agiso::Identity id;
    id.manufacturerCode = SEEDER_MANUFACTURER_CODE;
    id.deviceClass = 4;   // vetőgépek (Planters/Seeders)
    id.functionCode = static_cast<std::uint8_t>(isobus::NAME::Function::RateControl);
    id.ecuInstance = static_cast<std::uint8_t>(settings().ecu_instance);
    id.identityNumber = (identity_number_ + id.ecuInstance) & 0x1FFFFFu;
    id.partNumber = "SEEDER-V2";
    id.serialNumber = serial_;
    id.manufacturerName = "Isobus_ESP_seeder";
    id.hardwareId = hardware_;
    id.softwareVersion = SEEDER_FW_VERSION;
    id.productCode = "SEEDER-V2";
    id.productBrand = "Isobus_ESP_seeder";
    id.productModel = "Vetogep ESP32";
    return id;
}

agiso::Capabilities SeederImplement::capabilities() const {
    const seeder::Settings s = settings();
    const bool elec = seeder::electric_drive(s);
    agiso::Capabilities c;
    c.virtualTerminal = true;
    c.taskController = s.tc_enable != 0;
    // talajhajtásnál a dózist a hajtómű adja, a TC nem állíthatja
    c.rateChannels = s.tc_enable && s.tc_geo && elec ? seeder::MAX_METERS : 0;
    c.auxFunctions = {agiso::AuxType::BooleanMomentary};
    c.groundDrive = !elec;
    c.safeStateWithoutTractorSpeed = false;   // a sebesség forrását a mag választja (kerékjeladó, ISOBUS, AgOpenGPS)
    return c;
}

agiso::Geometry SeederImplement::geometry() const { return make_geometry(settings()); }

std::string SeederImplement::translate(const std::string &text, const std::string &language) const {
    if (language != "hu") return text;
    static const std::map<std::string, std::string> HU = {
        {"Device", "Vetogep"}, {"Work state", "Munkaallapot"}, {"Default data", "Alap PD keres"},
        {"Connector", "Csatlakozo"}, {"Type", "Csatl. tipus"}, {"Pivot X", "Csuklopont X"}, {"Boom", "Vetosor"},
        {"Working width", "Munkaszelesseg"}, {"Area", "Terulet"}, {"Section control", "Szakaszvez. allapot"},
        {"Turn on time", "Tehetetlenseg BE"}, {"Turn off time", "Tehetetlenseg KI"}, {"Sections", "Szakaszok"},
        {"Set sections", "Szakaszok kert"}, {"Section", "Szakasz"}, {"Width", "Szelesseg"}};
    const auto it = HU.find(text);
    return it == HU.end() ? text : it->second;
}

void SeederImplement::on_start(agiso::ImplementRuntime &runtime) {
    runtime_ = &runtime;
    vt_seen_ = false;
    standalone_ = true;
    tc_was_auto_ = tc_was_connected_ = false;
    last_service_ = false;
    {
        std::lock_guard<std::mutex> g(shared_.lock);
        runtime.set_area(shared_.core.persistent().total.area_m2);
        last_auto_ = shared_.core.tc_section_auto_requested();   // a TC megérkezésekor folytatódik
    }
    hooks_.started(runtime);
}

// ----------------------------------------------------------------------------- biztonság
void SeederImplement::enter_safe_state(agiso::SafeReason reason) {
    std::lock_guard<std::mutex> g(shared_.lock);
    shared_.core.stop_all();
    if (reason == agiso::SafeReason::StopAll) stopped_ = sim_stopped_ = true;
    service_blocked_ = true;
    if (const char *text = safe_text(reason)) shared_.core.notify(text);
}

bool SeederImplement::read_work_switch() {
    std::lock_guard<std::mutex> g(shared_.lock);
    const seeder::Settings &s = shared_.core.settings();
    const seeder::Status &st = shared_.core.status();
    if (seeder::electric_drive(s)) return st.work_down || (st.tc_section_auto && !s.work_sw_tc);
    if (s.sim_inputs) {
        // szimulált bemenetek: a gép mindig lent van, ezért az első kiemelést és leengedést is szimuláljuk;
        // a STOP gomb után nem indul magától
        return runtime_->get_operating() || (!sim_stopped_ && std::fmod(sim_lift_s_, 2.0f) >= 1.0f);
    }
    sim_stopped_ = false;
    return s.work_sw == 0 ? st.moving : st.work_down;   // munkakapcsoló nélkül a megállás és az elindulás számít
}

void SeederImplement::before_core(const agiso::Inputs &in, seeder::TickInputs &core_in) {
    // a nyelvet az alap választja (terminál vagy a „Nyelv” beállítás), de addig nem ismert, amíg nincs kapcsolat
    if (in.vtConnected || in.tcConnected) seeder::set_lang(lang_of(runtime_->get_language()));

    core_in.isobus.machine = speed_value(in.speeds.machineSelected);
    core_in.isobus.ground = speed_value(in.speeds.ground);
    core_in.isobus.wheel = speed_value(in.speeds.wheel);
    core_in.isobus.nmea = speed_value(in.speeds.gps);
    core_in.tc_connected = in.tcConnected;

    const bool was_standalone = standalone_;
    vt_seen_ = vt_seen_ || in.vtConnected;
    standalone_ = !vt_seen_;
    // a terminál menet közben jelent meg: a már futó (a kezelő által indított) vetés az alap felügyelete alá kerül
    if (was_standalone && !standalone_ && shared_.core.master()) last_master_ = false;

    sync_operation(in, core_in);
    sync_service(in, core_in.dt_s);
    sync_sections(in, core_in);

    if (tc_was_connected_ && !in.tcConnected) shared_.core.tc_clear_rate();   // a térkép előírt értéke érvénytelen
    tc_was_connected_ = in.tcConnected;
}

/// Elektromos hajtás: a „vetés BE” gomb (VT, web, joystick) csak az alap engedélyével marad bekapcsolva.
/// Talajhajtás: nincs gomb, az alap a gép leengedésekor engedélyez.
void SeederImplement::sync_operation(const agiso::Inputs &in, seeder::TickInputs &core_in) {
    seeder::Seeder &core = shared_.core;
    const bool stop = runtime_->get_reason_active(agiso::SafeReason::StopAll);
    const bool down = core.status().work_down;
    if (seeder::electric_drive(core.settings())) {
        const bool pressed = core.master() && !last_master_;
        if (core.master() && !runtime_->get_operating()) {
            const bool allowed = standalone_ ? !stop : (pressed && runtime_->request_operation(true));
            if (!allowed) {
                core.set_master(false);
                if (pressed) core.notify(stop ? tr("Az ISOBUS STOP gomb nyomva") : tr("Nem indítható: nincs terminálkapcsolat"));
            }
        } else if (!core.master() && runtime_->get_operating()) {
            runtime_->request_operation(false);
        }
        last_master_ = core.master();
    } else {
        last_master_ = false;
        if (core.settings().sim_inputs && !runtime_->get_operating()) sim_lift_s_ += core_in.dt_s;
        if (!last_down_ && down && !stop) stopped_ = false;
        core_in.permission = standalone_ ? !stopped_ : in.operating;
        if (core_in.permission) {
            lift_told_ = false;
        } else if (down && !lift_told_ && core.status().moving) {
            lift_told_ = true;
            core.notify(tr("Indításhoz emeld ki, majd engedd le a gépet"));
        }
    }
    last_down_ = down;
}

/// Álló gépen forgó motor (leforgatás, önhangolás, beszorulás-próba, csőfeltöltés): az alap „service” engedélye kell.
/// Leforgatásnál a gombot nyomva kell tartani; a többi magától fut, ezért a STOP-nak a képernyőn kell lennie.
void SeederImplement::sync_service(const agiso::Inputs &in, float dt_s) {
    seeder::Seeder &core = shared_.core;
    const bool wanted = !core.master() && core.service_requested();
    // leállítás után a még nyomva tartott gomb (a terminál 200 ms-onként ismétli) nem indíthat újra: előbb el kell engedni
    idle_s_ = wanted ? 0.0f : idle_s_ + dt_s;
    if (idle_s_ >= 0.5f) service_blocked_ = false;
    if (wanted && service_blocked_) {
        core.stop_all();
    } else if (wanted && standalone_) {
        if (runtime_->get_reason_active(agiso::SafeReason::StopAll)) core.stop_all();
    } else if (wanted) {
        const bool held = core.crank_held();
        const bool running = last_service_ ? in.service
                                           : runtime_->begin_service(held ? agiso::Service::WhileHeld
                                                                          : agiso::Service::WhileScreenShown);
        if (!running) {
            core.stop_all();
            service_blocked_ = true;
            core.notify(tr("A motor csak álló gépen, a gép képernyőjéről forgatható"));
        } else if (held) {
            runtime_->hold_service();
        }
    } else if (last_service_) {
        runtime_->end_service();
    }
    last_service_ = !standalone_ && !core.master() && core.service_requested();
}

/// A TC szakaszolását az alap dönti el, a mag a kész eredményt kapja. Ha a szakaszforrás (TC vagy AgOpenGPS) kiesik,
/// a lezárt szakasz zárva marad: a kezelő nyithatja ki, vagy a visszatérő forrás.
void SeederImplement::sync_sections(const agiso::Inputs &in, const seeder::TickInputs &core_in) {
    seeder::Seeder &core = shared_.core;
    const seeder::Settings &s = core.settings();
    const int n = seeder::section_count(s);
    const bool wanted = core.tc_section_auto_requested();
    bool automatic = in.sectionSource == agiso::SectionSource::TaskController;

    if (wanted != last_auto_) {   // a kezelő váltott (gomb, web, joystick)
        if (automatic != wanted && !runtime_->request_automatic_sections(wanted)) core.tc_set_section_auto(automatic);
        else automatic = wanted;
        if (!core.tc_section_auto_requested()) restore_lost_sections();
    } else if (automatic && !wanted) {   // a TC kapcsolta be
        core.tc_set_section_auto(true);
    } else if (!automatic && wanted) {
        if (tc_was_auto_ && !in.tcConnected) {
            bool open[seeder::MAX_SECTIONS] = {false, false};
            for (int i = 0; i < n; ++i) open[i] = runtime_->get_section_selected(static_cast<std::size_t>(i));
            close_lost_sections(open);   // a mag automatában marad: jelzi a TC kiesését, és utána folytatja
        } else if (tc_was_auto_) {
            core.tc_set_section_auto(false);   // a TC kapcsolta ki
        } else if (in.tcConnected && runtime_->request_automatic_sections(true)) {
            restore_lost_sections();   // a TC visszatért: innen ismét ő nyit és zár
            automatic = true;
        }
    }
    last_auto_ = core.tc_section_auto_requested();
    tc_was_auto_ = automatic;

    // AgOpenGPS (UDP)
    const bool aog = s.sec_src == 2 && s.aog_enable && core.status().sec_auto_req;
    const bool aog_ok = core_in.aog.connected && core_in.aog.sections_valid;
    if (aog && aog_ok) {
        if (!aog_was_auto_) restore_lost_sections();
        for (int i = 0; i < n; ++i) aog_wanted_[i] = n == 2 ? ((core_in.aog.sections >> i) & 1u) != 0 : core_in.aog.sections != 0;
    } else if (aog && aog_was_auto_) {
        close_lost_sections(aog_wanted_);
    }
    aog_was_auto_ = aog && aog_ok;

    // mit jelentsen az alap a TC-nek: automatában a kezelő engedélye (a TC-ét ő teszi hozzá), különben a tényleges állapot
    const seeder::Status &st = core.status();
    for (int i = 0; i < n; ++i) {
        const bool enabled = n == 2 ? st.meter[i].enabled : (st.meter[0].enabled || (st.meter_count > 1 && st.meter[1].enabled));
        runtime_->select_section(static_cast<std::size_t>(i), automatic ? enabled : st.section_on[i]);
        if (automatic) core.tc_set_section_setpoint(i, static_cast<std::size_t>(i) < in.sections.size() && in.sections[static_cast<std::size_t>(i)]);
    }
}

void SeederImplement::close_lost_sections(const bool (&wanted)[seeder::MAX_SECTIONS]) {
    const seeder::Settings &s = shared_.core.settings();
    for (int m = 0; m < seeder::meter_count(s); ++m) {
        if (wanted[seeder::section_count(s) == 2 ? m : 0] || !shared_.core.meter_enabled(m)) continue;
        shared_.core.set_meter(m, false);
        closed_by_loss_[m] = true;
    }
}

void SeederImplement::restore_lost_sections() {
    for (int m = 0; m < seeder::MAX_METERS; ++m) {
        if (closed_by_loss_[m]) shared_.core.set_meter(m, true);
        closed_by_loss_[m] = false;
    }
}

std::optional<agiso::Speed> SeederImplement::choose_speed(const agiso::SpeedSources &) {
    // a „Sebesség forrása” beállítás szerint a mag választ; az alap ezzel számol területet és engedélyez szervizmozgást
    std::lock_guard<std::mutex> g(shared_.lock);
    const seeder::Status &st = shared_.core.status();
    if (!st.speed_valid) return std::nullopt;
    agiso::Speed speed;
    speed.kmh = st.speed_kmh;
    return speed;
}

// ----------------------------------------------------------------------------- terminál
agiso::ObjectPool SeederImplement::object_pool(const std::string &language) const {
    agiso::ObjectPool p;
    p.data = pools_[index_of(language)].data;
    p.size = pools_[index_of(language)].size;
    p.version = SeederApp::pool_version(lang_of(language));
    p.ownScaling = true;
    return p;
}

// A pool feltöltése darabokban, minden darabot a terminál valódi méreteihez igazítva (pool_scaler) – a pool teljes
// másolata nélkül, mert PSRAM nélküli panelen (RCv1.7) a ~180 kB-os másolatnak nincs hely. A könyvtár saját méretezése
// a softkey-képeket a maszk arányában nagyítja, ami nem négyzetes / eltérő arányú softkey-knél kilógó ikonokat ad.
// Az alap ezt az egy függvényt hívja a CAN szálból.
bool SeederImplement::read_object_pool(const isobus::VirtualTerminalClient &terminal, const std::string &language,
                                       std::uint32_t offset, std::uint32_t count, std::uint8_t *buffer) const {
    const int i = index_of(language);
    if (offset == 0) {
        ScaleTarget t;
        t.mask_px = terminal.get_number_x_pixels();
        t.key_w = terminal.get_softkey_x_axis_pixels();
        t.key_h = terminal.get_softkey_y_axis_pixels();
        t.font_supported = [&terminal](std::uint8_t c) {
            return terminal.get_font_size_supported(static_cast<isobus::VirtualTerminalClient::FontSize>(c));
        };
        t.aux_objects = terminal.get_connected_vt_version() != isobus::VirtualTerminalClient::VTVersion::Version2OrOlder;
        scale_ = std::move(t);
    }
    return scale_pool_range(pools_[i].data, pools_[i].size, vt::POOL_TABLES[i], scale_, offset, count, buffer);
}

// ----------------------------------------------------------------------------- joystick (AUX-N)
void SeederImplement::on_aux_event(const agiso::AuxEvent &e) {
    // egy bekapcsolva maradt vagy újraindult joystick állapota nem lenyomás: csak az, amit az alap annak jelez
    bool &active = aux_active_[e.functionId];
    active = e.value1 != 0 && (active || e.activated);
    if (active || e.value1 == 0) aux_.on_input(e.functionId, e.value1);
}

std::vector<agiso::AuxDevice> SeederImplement::load_aux_assignments() {
    std::vector<agiso::AuxDevice> r;
    for (const AuxDevice &dev : aux_.devices()) {
        agiso::AuxDevice o;
        o.name = dev.name;
        o.model = dev.model;
        for (const auto &a : dev.list) o.assignments.push_back({a.function, a.input, static_cast<agiso::AuxType>(a.type)});
        r.push_back(std::move(o));
    }
    return r;
}

void SeederImplement::save_aux_assignments(const std::vector<agiso::AuxDevice> &devices) {
    std::vector<AuxDevice> r;
    for (const auto &dev : devices) {
        AuxDevice o;
        o.name = dev.name;
        o.model = dev.model;
        for (const auto &a : dev.assignments) o.list.push_back({a.functionId, a.inputId, static_cast<std::uint8_t>(a.type)});
        r.push_back(std::move(o));
    }
    aux_.store_all(std::move(r));
}

std::vector<AuxDevice> active_aux_assignments(isobus::VirtualTerminalClient &vt) {
    // A könyvtár ezeket védett (protected) tagban tartja; a tagmutató nyelvileg szabályos út hozzájuk. A tárolt (preferált)
    // lista nem jó erre: az akkor is megmarad, ha a gombot közben egy másik gép funkciójához rendelték.
    struct Access : isobus::VirtualTerminalClient {
        static auto devices() { return &Access::assignedAuxiliaryInputDevices; }
        static auto mutex() { return &Access::auxiliaryAssignmentMutex; }
    };
    std::vector<AuxDevice> out;
    isobus::Mutex &mutex = vt.*Access::mutex();
    LOCK_GUARD(isobus::Mutex, mutex);
    for (const auto &dev : vt.*Access::devices()) {
        if (!dev.ready) continue;
        AuxDevice a;
        a.name = dev.name;
        a.model = dev.modelIdentificationCode;
        for (const auto &f : dev.functions)
            a.list.push_back({f.functionObjectID, f.inputObjectID, static_cast<std::uint8_t>(f.functionType)});
        out.push_back(a);
    }
    return out;
}

// ----------------------------------------------------------------------------- Task Controller: ami az alapon túl van
bool SeederImplement::extend_ddop(isobus::DeviceDescriptorObjectPool &p, const std::string &language) const {
    const seeder::Settings s = settings();
    const seeder::Lang l = lang_of(language);
    const bool geo = s.tc_geo && seeder::electric_drive(s);
    constexpr std::uint8_t DEF = static_cast<std::uint8_t>(PDO::PropertiesBit::MemberOfDefaultSet);
    constexpr std::uint8_t SET = static_cast<std::uint8_t>(PDO::PropertiesBit::Settable);
    constexpr std::uint8_t CHANGE = static_cast<std::uint8_t>(PDO::AvailableTriggerMethods::OnChange);
    constexpr std::uint8_t TIME = static_cast<std::uint8_t>(PDO::AvailableTriggerMethods::TimeInterval);
    constexpr std::uint8_t TOTAL = static_cast<std::uint8_t>(PDO::AvailableTriggerMethods::Total);
    bool ok = true;
    auto text = [l](const char *hu) { return std::string(seeder::tr_in(l, hu)); };
    auto process = [&](std::uint16_t parent, const std::string &name, DDI ddi, std::uint16_t unit, std::uint8_t properties,
                       std::uint8_t triggers, std::uint16_t id) {
        ok = ok && p.add_device_process_data(name, d(ddi), unit, properties, triggers, id) &&
             agiso::ddop::add_child(p, parent, id);
    };
    process(agiso::ddop::DEVICE_OBJECT, text(TRN("Munkaido")), DDI::EffectiveTotalTime, ID_U_MIN, DEF, TOTAL, ID_TIME);
    process(agiso::ddop::DEVICE_OBJECT, text(TRN("Megtett ut")), DDI::EffectiveTotalDistance, ID_U_KM, DEF, TOTAL, ID_DIST);
    if (geo)
        process(agiso::ddop::DEVICE_OBJECT, text(TRN("Terkep allapot")), DDI::PrescriptionControlState, NUL, DEF | SET,
                CHANGE | TIME, ID_RX_STATE);
    ok = ok && p.add_device_property(text(TRN("Muvelet")), 2, d(DDI::ActualCulturalPractice), NUL, ID_OPTYPE) &&   // 2 = vetés
         agiso::ddop::add_child(p, agiso::ddop::BOOM_OBJECT, ID_OPTYPE);
    // adagolók (termék / bin): dokumentáció + TC-GEO előírt érték kg/ha-ban
    for (int m = 0; m < seeder::meter_count(s); ++m) {
        const auto id = static_cast<std::uint16_t>(ID_BIN0 + m * 10);
        char name[20];
        std::snprintf(name, sizeof(name), seeder::tr_in(l, TRN("Adagolo %d")), m + 1);
        ok = ok && p.add_device_element(name, static_cast<std::uint16_t>(EN_BIN0 + m), agiso::ddop::BOOM_OBJECT,
                                        DEO::Type::Bin, id);
        process(id, text(TRN("Eloirt ertek")), DDI::SetpointMassPerAreaApplicationRate, ID_U_KGHA,
                static_cast<std::uint8_t>(DEF | (geo ? SET : 0)), CHANGE, static_cast<std::uint16_t>(id + 1));
        process(id, text(TRN("Tenyleges ertek")), DDI::ActualMassPerAreaApplicationRate, ID_U_KGHA, DEF, CHANGE | TIME,
                static_cast<std::uint16_t>(id + 2));
        process(id, text(TRN("Kijuttatott")), DDI::ApplicationTotalMass_kg, ID_U_KG, DEF, TOTAL, static_cast<std::uint16_t>(id + 3));
        process(id, text(TRN("Osszes kijuttatott")), DDI::LifetimeApplicationTotalMass, ID_U_KG, DEF, TOTAL,
                static_cast<std::uint16_t>(id + 4));
    }
    ok = ok && p.add_device_value_presentation(text(TRN("perc")), 0, 1.0f / 60.0f, 0, ID_U_MIN);
    ok = ok && p.add_device_value_presentation("km", 0, 0.000001f, 2, ID_U_KM);
    ok = ok && p.add_device_value_presentation("kg/ha", 0, 0.01f, 1, ID_U_KGHA);
    return ok && p.add_device_value_presentation("kg", 0, 1.0f, 0, ID_U_KG);
}

bool SeederImplement::tc_read(std::uint16_t element, std::uint16_t ddi, std::int32_t &value) {
    std::lock_guard<std::mutex> g(shared_.lock);
    const seeder::Status &st = shared_.core.status();
    const seeder::Totals &total = shared_.core.persistent().total;
    const int bin = bin_of(element);
    switch (static_cast<DDI>(ddi)) {
    case DDI::EffectiveTotalTime: value = static_cast<std::int32_t>(total.work_time_s); return true;
    case DDI::EffectiveTotalDistance: value = static_cast<std::int32_t>(total.distance_m * 1000.0); return true;
    case DDI::PrescriptionControlState: value = st.tc_rate ? 1 : 0; return true;
    default: break;
    }
    if (bin < 0) return false;
    switch (static_cast<DDI>(ddi)) {
    case DDI::SetpointMassPerAreaApplicationRate: value = kgha_to_ddi(st.meter[bin].target_rate); return true;
    case DDI::ActualMassPerAreaApplicationRate: value = kgha_to_ddi(st.meter[bin].actual_rate); return true;
    case DDI::ApplicationTotalMass_kg:
    case DDI::LifetimeApplicationTotalMass: value = static_cast<std::int32_t>(total.kg[bin]); return true;
    default: return false;
    }
}

bool SeederImplement::tc_write(std::uint16_t element, std::uint16_t ddi, std::int32_t value) {
    std::lock_guard<std::mutex> g(shared_.lock);
    seeder::Seeder &core = shared_.core;
    if (!core.settings().tc_geo || !seeder::electric_drive(core.settings())) return false;
    if (ddi == d(DDI::PrescriptionControlState)) {
        if (value == 0) core.tc_clear_rate();
        return true;
    }
    if (ddi != d(DDI::SetpointMassPerAreaApplicationRate) || bin_of(element) < 0) return false;
    core.tc_set_rate(bin_of(element), static_cast<float>(value) / 100.0f);
    return true;
}

void SeederImplement::after_core(const agiso::Inputs &in) {
    if (!in.tcConnected) return;
    const seeder::Status &st = shared_.core.status();
    for (int m = 0; m < st.meter_count; ++m) {
        const std::int32_t rate = kgha_to_ddi(st.meter[m].actual_rate);
        if (rate == last_rate_[m]) continue;
        last_rate_[m] = rate;
        runtime_->tc_value_changed(static_cast<std::uint16_t>(EN_BIN0 + m), d(DDI::ActualMassPerAreaApplicationRate));
    }
}

} // namespace app
