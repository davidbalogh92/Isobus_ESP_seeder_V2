// Teljes ISOBUS-szimuláció PC-n, virtuális CAN-buszon, hardver nélkül:
//   0. csatorna: a saját vetőgép ECU (SeederApp – ugyanaz a kód, mint az ESP32-n)
//   1. csatorna: egy VT-szerver és egy TC-szerver (AgIsoStack++)
// Ellenőrzi: címfoglalás, object pool feltöltés (+ átméretezés más VT felbontásra), VT értékfrissítés,
// softkey és beviteli események, DDOP feltöltés, TC-SEC szakaszparancs, TC-GEO előírt érték (kg/ha),
// a terminál nyelve szerinti pool (magyar / angol), és nyelvváltáskor az újracsatlakozás a másik poollal.
//
// Használat: isobus_sim <object_pool.iop> <object_pool_en.iop> [vt_szélesség=400] [softkey_szélesség=120]
//            [softkey_magasság=80] [vt_nyelv=hu | en | de | - (nem küld nyelvet)] [safety | ground]
// safety: STOP gomb, terminál- és TC-kiesés (elektromos hajtás); ground: talajhajtás indítása leengedéssel.
#include "ext_display.hpp"
#include "ext_display_protocol.h"
#include "seeder_app.hpp"

#include "seeder/vt_ids.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/virtual_can_plugin.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/isobus/isobus_shortcut_button_interface.hpp"
#include "isobus/isobus/isobus_standard_data_description_indices.hpp"
#include "isobus/isobus/isobus_task_controller_server.hpp"
#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <mutex>
#include <thread>

using namespace std::chrono_literals;

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "[ OK ]" : "[HIBA]", what);
    if (!ok) ++failures;
}

class QuietLogger : public isobus::CANStackLogger {
public:
    void sink_CAN_stack_log(LoggingLevel level, const std::string &text) override {
        if (level >= LoggingLevel::Warning) std::cout << "  [stack] " << text << "\n";
    }
};

// ------------------------------------------------------------------ minimális VT szerver
class SimVT : public isobus::VirtualTerminalServer {
public:
    SimVT(std::shared_ptr<isobus::InternalControlFunction> cf, std::uint16_t px, std::uint8_t sk, std::uint8_t skh)
        : VirtualTerminalServer(cf), px_(px), sk_(sk), skh_(skh) {}
    using VirtualTerminalServer::update; // a könyvtárban protected
    bool get_is_enough_memory(std::uint32_t) const override { return true; }
    VTVersion get_version() const override { return VTVersion::Version4; }
    std::uint8_t get_number_of_navigation_soft_keys() const override { return 0; }
    std::uint8_t get_soft_key_descriptor_x_pixel_width() const override { return sk_; }
    std::uint8_t get_soft_key_descriptor_y_pixel_height() const override { return skh_; }
    std::uint8_t get_number_of_possible_virtual_soft_keys_in_soft_key_mask() const override { return 64; }
    std::uint8_t get_number_of_physical_soft_keys() const override { return 10; }
    std::uint16_t get_data_mask_area_size_x_pixels() const override { return px_; }
    std::uint16_t get_data_mask_area_size_y_pixels() const override { return px_; }
    void suspend_working_set(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>, std::uint8_t, std::uint16_t,
                             std::uint16_t, std::uint8_t) override {}
    SupportedWideCharsErrorCode get_supported_wide_chars(std::uint8_t, std::uint16_t, std::uint16_t, std::uint8_t &,
                                                         std::vector<std::uint8_t> &) override {
        return SupportedWideCharsErrorCode::AnyOtherError;
    }
    std::vector<std::array<std::uint8_t, 7>> get_versions(isobus::NAME) override { return {}; }
    std::vector<std::array<std::uint8_t, 32>> get_extended_versions(isobus::NAME) override { return {}; }
    std::vector<std::uint8_t> get_supported_objects() const override {
        std::vector<std::uint8_t> v;
        for (std::uint8_t i = 0; i <= 47; ++i) v.push_back(i);
        return v;
    }
    std::vector<std::uint8_t> load_version(const std::vector<std::uint8_t> &, isobus::NAME) override { return {}; }
    bool save_version(const std::vector<std::uint8_t> &, const std::vector<std::uint8_t> &, isobus::NAME) override {
        ++saved;
        return true;
    }
    bool delete_version(const std::vector<std::uint8_t> &, isobus::NAME) override { return true; }
    bool delete_all_versions(std::uint8_t, isobus::NAME) override { return true; }
    bool delete_object_pool(isobus::NAME) override { return true; }
    std::uint16_t abort_input(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>) override { return 0xFFFF; }
    void handle_unexpected_working_set_shutdown(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet>,
                                                UnexpectedShutdownReason) override {}
    void object_pool_parse_finished(std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> ws,
                                    bool success) override {
        parsed = success;
        working_set = ws;
        if (success) {
            // feltöltés után ez a working set kerül előtérbe (a valódi VT-n a kezelő választaná ki)
            activeWorkingSet = ws;
            auto cf = ws->get_control_function();
            if (cf) activeWorkingSetMasterAddress = cf->get_address();
        }
    }
    std::shared_ptr<isobus::VTObject> obj(std::uint16_t id) {
        return working_set ? working_set->get_object_by_id(id) : nullptr;
    }
    std::uint32_t number(std::uint16_t id) {
        auto o = std::dynamic_pointer_cast<isobus::OutputNumber>(obj(id));
        return o ? o->get_value() : 0xFFFFFFFFu;
    }
    std::uint16_t pointer(std::uint16_t id) {
        auto o = std::dynamic_pointer_cast<isobus::ObjectPointer>(obj(id));
        return o ? o->get_value() : 0xFFFF;
    }
    bool hidden(std::uint16_t id) {
        auto o = std::dynamic_pointer_cast<isobus::Container>(obj(id));
        return o ? o->get_hidden() : true;
    }
    std::string str(std::uint16_t id) {
        auto o = std::dynamic_pointer_cast<isobus::OutputString>(obj(id));
        return o ? o->get_value() : std::string();
    }
    std::uint16_t rect_width(std::uint16_t id) {
        auto o = obj(id);
        return o ? o->get_width() : 0;
    }
    bool parsed = false;
    int saved = 0;
    std::shared_ptr<isobus::VirtualTerminalServerManagedWorkingSet> working_set;

private:
    std::uint16_t px_;
    std::uint8_t sk_;
    std::uint8_t skh_;
};

// A softkey-k (és a working set jelölő) képei beleférnek-e a VT softkey-méretébe.
int keys_overflowing(SimVT &vt, unsigned kw, unsigned kh, int &checked) {
    int bad = 0;
    checked = 0;
    if (!vt.working_set) return -1;
    for (const auto &kv : vt.working_set->get_object_tree()) {
        const auto &o = kv.second;
        if (!o) continue;
        const auto t = o->get_object_type();
        if (t != isobus::VirtualTerminalObjectType::Key && t != isobus::VirtualTerminalObjectType::WorkingSet) continue;
        for (std::uint16_t i = 0; i < o->get_number_children(); ++i) {
            auto c = vt.obj(o->get_child_id(i));
            if (auto op = std::dynamic_pointer_cast<isobus::ObjectPointer>(c)) c = vt.obj(op->get_value());
            auto pic = std::dynamic_pointer_cast<isobus::PictureGraphic>(c);
            if (!pic || !pic->get_actual_width()) continue;
            const int w = pic->get_width();
            const int h = static_cast<int>(std::lround(static_cast<double>(pic->get_actual_height()) * w /
                                                       pic->get_actual_width()));
            const int x = o->get_child_x(i), y = o->get_child_y(i);
            ++checked;
            if (x < 0 || y < 0 || x + w > static_cast<int>(kw) || y + h > static_cast<int>(kh)) {
                if (bad < 5)
                    std::printf("       kilóg: objektum %u, kép %u: %d,%d %d×%d (gomb %u×%u)\n", kv.first,
                                c->get_id(), x, y, w, h, kw, kh);
                ++bad;
            }
        }
    }
    return bad;
}

// ------------------------------------------------------------------ minimális TC szerver
class SimTC : public isobus::TaskControllerServer {
public:
    explicit SimTC(std::shared_ptr<isobus::InternalControlFunction> cf)
        : TaskControllerServer(cf, 1, 16, 16,
                               isobus::TaskControllerOptions().with_documentation().with_implement_section_control()
                                   .with_tc_geo_without_position_based_control()) {}
    bool activate_object_pool(std::shared_ptr<isobus::ControlFunction>, ObjectPoolActivationError &,
                              ObjectPoolErrorCodes &, std::uint16_t &, std::uint16_t &) override {
        activated = true;
        return true;
    }
    bool change_designator(std::shared_ptr<isobus::ControlFunction>, std::uint16_t,
                           const std::vector<std::uint8_t> &) override { return true; }
    bool deactivate_object_pool(std::shared_ptr<isobus::ControlFunction>) override { return true; }
    bool delete_device_descriptor_object_pool(std::shared_ptr<isobus::ControlFunction>,
                                              ObjectPoolDeletionErrors &) override { return true; }
    bool get_is_stored_device_descriptor_object_pool_by_structure_label(std::shared_ptr<isobus::ControlFunction>,
                                                                        const std::vector<std::uint8_t> &,
                                                                        const std::vector<std::uint8_t> &) override {
        return false;
    }
    bool get_is_stored_device_descriptor_object_pool_by_localization_label(
        std::shared_ptr<isobus::ControlFunction>, const std::array<std::uint8_t, 7> &) override { return false; }
    bool get_is_enough_memory_available(std::uint32_t) override { return true; }
    void identify_task_controller(std::uint8_t) override {}
    void on_client_version_received(std::shared_ptr<isobus::ControlFunction>, std::uint8_t) override {}
    void on_client_timeout(std::shared_ptr<isobus::ControlFunction>) override {}
    void on_process_data_acknowledge(std::shared_ptr<isobus::ControlFunction>, std::uint16_t, std::uint16_t,
                                     std::uint8_t, ProcessDataCommands) override {}
    bool on_value_command(std::shared_ptr<isobus::ControlFunction>, std::uint16_t, std::uint16_t ddi,
                          std::int32_t value, std::uint8_t &) override {
        (void)ddi;
        (void)value;
        ++values;
        return true;
    }
    bool store_device_descriptor_object_pool(std::shared_ptr<isobus::ControlFunction> client,
                                             const std::vector<std::uint8_t> &pool, bool) override {
        this->client = client;
        ddop_bytes = pool.size();
        return true;
    }
    using TaskControllerServer::send_set_value;
    std::shared_ptr<isobus::ControlFunction> client;
    std::size_t ddop_bytes = 0;
    bool activated = false;
    int values = 0;
};

// ------------------------------------------------------------------ külső kijelző (Isobus_ExtDisplay_esp32 szerep)
struct SimDisplay {
    std::shared_ptr<isobus::InternalControlFunction> cf;
    std::shared_ptr<isobus::PartneredControlFunction> partner;
    std::mutex m;
    std::vector<std::array<std::uint8_t, 8>> rx;
    std::uint8_t counter = 0;
    std::uint8_t screen = EXTDISP_SCREEN_MAIN;
    static void on_msg(const isobus::CANMessage &msg, void *self) {
        auto *d = static_cast<SimDisplay *>(self);
        const auto &v = msg.get_data();
        if (v.size() != 8) return;
        std::array<std::uint8_t, 8> a{};
        std::copy(v.begin(), v.end(), a.begin());
        std::lock_guard<std::mutex> g(d->m);
        d->rx.push_back(a);
    }
    bool send(const std::uint8_t *f) {
        return isobus::CANNetworkManager::CANNetwork.send_can_message(EXTDISP_PGN, f, 8, cf, partner);
    }
    bool heartbeat(std::uint8_t flags) {
        extdisp_heartbeat_t h{counter++, flags, screen};
        std::uint8_t f[8];
        extdisp_encode_heartbeat(&h, f);
        return send(f);
    }
    int count(std::uint8_t id) {
        std::lock_guard<std::mutex> g(m);
        int n = 0;
        for (const auto &f : rx) n += f[0] == id;
        return n;
    }
    bool last(std::uint8_t id, std::array<std::uint8_t, 8> &out) {
        std::lock_guard<std::mutex> g(m);
        for (auto it = rx.rbegin(); it != rx.rend(); ++it)
            if ((*it)[0] == id) {
                out = *it;
                return true;
            }
        return false;
    }
    bool ack_for(std::uint8_t cmd, extdisp_ack_t &a) {
        std::lock_guard<std::mutex> g(m);
        for (auto it = rx.rbegin(); it != rx.rend(); ++it)
            if ((*it)[0] == EXTDISP_ID_ACK && (*it)[1] == cmd) return extdisp_decode_ack(it->data(), 8, &a) == EXTDISP_OK;
        return false;
    }
    void clear() {
        std::lock_guard<std::mutex> g(m);
        rx.clear();
    }
};

std::function<void()> bus_poll;

bool wait_for(const std::function<bool()> &cond, const std::function<void()> &step, int seconds) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(seconds)) {
        step();
        if (cond()) return true;
        for (int i = 0; i < 9; ++i) {   // 20 ms-os vezérlési ciklus, közte 2 ms-onként busz, mint az ESP32-n
            std::this_thread::sleep_for(2ms);
            if (bus_poll) bus_poll();
        }
        std::this_thread::sleep_for(2ms);
    }
    return false;
}
} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 4096);   // összeomláskor is látszódjon, meddig jutott
    if (argc < 3) {
        std::cerr << "Használat: isobus_sim <object_pool.iop> <object_pool_en.iop> [vt_px] [softkey_px] "
                     "[softkey_magasság_px] [hu|en|de|-]\n";
        return 2;
    }
    const std::uint16_t vt_px = argc > 3 ? static_cast<std::uint16_t>(std::atoi(argv[3])) : 400;
    const std::uint8_t sk_px = argc > 4 ? static_cast<std::uint8_t>(std::atoi(argv[4])) : 120;
    const std::uint8_t skh_px = argc > 5 ? static_cast<std::uint8_t>(std::atoi(argv[5])) : 80;
    const std::string vt_lang = argc > 6 ? argv[6] : "hu";
    const std::string mode = argc > 7 ? argv[7] : "";
    auto read_file = [](const char *path) {
        std::ifstream f(path, std::ios::binary);
        return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    const std::vector<std::uint8_t> pool = read_file(argv[1]);
    const std::vector<std::uint8_t> pool_en = read_file(argv[2]);
    if (pool.empty() || pool_en.empty()) return 2;

    static QuietLogger logger;
    isobus::CANStackLogger::set_can_stack_logger_sink(&logger);
    isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Warning);
    isobus::CANHardwareInterface::set_number_of_can_channels(2);
    isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, std::make_shared<isobus::VirtualCANPlugin>("seeder"));
    isobus::CANHardwareInterface::assign_can_channel_frame_handler(1, std::make_shared<isobus::VirtualCANPlugin>("seeder"));
    if (!isobus::CANHardwareInterface::start()) return 3;
    std::this_thread::sleep_for(100ms);

    // --- szerverek az 1. csatornán
    isobus::NAME vt_name(0);
    vt_name.set_arbitrary_address_capable(true);
    vt_name.set_industry_group(2);
    vt_name.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::VirtualTerminal));
    vt_name.set_identity_number(1);
    vt_name.set_manufacturer_code(1407);
    auto vt_cf = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(vt_name, 1, 0x26);
    isobus::NAME tc_name(0);
    tc_name.set_arbitrary_address_capable(true);
    tc_name.set_industry_group(2);
    tc_name.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::TaskController));
    tc_name.set_identity_number(2);
    tc_name.set_manufacturer_code(1407);
    auto tc_cf = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(tc_name, 1, 0xF7);
    SimVT vt(vt_cf, vt_px, sk_px, skh_px);
    vt.initialize();
    // a terminál nyelve (Language Command): kérésre válaszol, "-" esetén nem küld nyelvet
    if (vt_lang != "-") {
        vt.get_language_command_interface().set_language_code(vt_lang);
        vt.get_language_command_interface().set_country_code(vt_lang == "hu" ? "HU" : "GB");
    }
    if (!vt.get_language_command_interface().get_initialized()) vt.get_language_command_interface().initialize();
    SimTC tc(tc_cf);
    tc.initialize();
    // külső kijelző: saját NAME (mezőgazdaság, funkciókód 135, gyártókód 0), a vetőgépet NAME-szűrővel keresi
    SimDisplay disp;
    {
        isobus::NAME n(0);
        n.set_arbitrary_address_capable(true);
        n.set_industry_group(2);
        n.set_device_class(0);
        n.set_function_code(135);
        n.set_identity_number(0x0A1B2C);
        n.set_manufacturer_code(0);
        disp.cf = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(n, 1, 0x50);
        disp.partner = isobus::CANNetworkManager::CANNetwork.create_partnered_control_function(
            1, {isobus::NAMEFilter(isobus::NAME::NAMEParameters::IndustryGroup, 2),
                isobus::NAMEFilter(isobus::NAME::NAMEParameters::FunctionCode,
                                   static_cast<std::uint8_t>(isobus::NAME::Function::RateControl)),
                isobus::NAMEFilter(isobus::NAME::NAMEParameters::ManufacturerCode, 0)});
        disp.partner->add_parameter_group_number_callback(EXTDISP_PGN, &SimDisplay::on_msg, &disp, disp.cf);
    }

    // --- saját ECU a 0. csatornán (szimulált sebesség és bemenetek: turbina, adagolók, munkakapcsoló)
    app::Shared shared;
    {
        seeder::Settings s = seeder::default_settings();
        s.speed_src = 3;
        s.sim_speed = 8.0f;
        s.sim_inputs = 1;
        s.tc_geo = 1;
        s.drive_type = mode == "ground" ? 0 : 1;
        if (mode == "ground") s.sim_inputs = 0;   // a munkakapcsolót a teszt mozgatja
        seeder::normalize(s);
        shared.core.load(s, seeder::Persistent{});
    }
    app::SeederApp seeder_app(shared);
    check(seeder_app.start(0, {pool.data(), static_cast<std::uint32_t>(pool.size())},
                           {pool_en.data(), static_cast<std::uint32_t>(pool_en.size())}),
          "ECU indítás");

    app::HwInputs hw;
    hw.work_contact = true;
    bool vt_on = true, tc_on = true;
    auto last_step = std::chrono::steady_clock::now();
    auto step = [&]() {
        const auto now = std::chrono::steady_clock::now();
        seeder_app.update(std::chrono::duration<float>(now - last_step).count(), hw);
        last_step = now;
        if (vt_on) vt.update();
        if (tc_on) tc.update();
    };
    bus_poll = [&] {
        seeder_app.poll();
        if (vt_on) vt.update();
    };
    // a kezelő a terminálon: egy softkey lenyomása / nyomva tartása / elengedése
    using Key = isobus::VirtualTerminalBase::KeyActivationCode;
    auto key_event = [&](std::uint16_t key, Key action) {
        vt.send_soft_key_activation_message(action, key, vt::SK_MAIN[1][1], 2, vt.working_set->get_control_function());
    };
    auto press = [&](std::uint16_t key) {
        key_event(key, Key::ButtonPressedOrLatched);
        key_event(key, Key::ButtonUnlatchedOrReleased);
    };
    auto sowing = [&] {   // tényleg hajt-e valamit
        std::lock_guard<std::mutex> g(shared.lock);
        const auto &o = shared.core.outputs();
        return o.motor_pwm_pct[0] > 0.0f || o.motor_pwm_pct[1] > 0.0f || o.clutch_drive[0] || o.clutch_drive[1];
    };
    auto run = [&](int seconds) { wait_for([] { return false; }, step, seconds); };
    std::printf("VT szimulált felbontás: %u×%u, softkey %u×%u\n", vt_px, vt_px, sk_px, skh_px);
    check(wait_for([&] { return seeder_app.diag().address_claimed; }, step, 10), "címfoglalás");
    check(wait_for([&] { return seeder_app.diag().vt_connected; }, step, 90), "VT kapcsolat, object pool feltöltve");
    check(vt.parsed, "a VT szerver hibátlanul feldolgozta a (méretezett) poolt");
    {
        const bool hu = vt_lang == "hu";
        const auto d = seeder_app.diag();
        std::printf("       terminál nyelve: \"%s\", pool: %s, állapotsor: \"%s\"\n", d.vt_language.c_str(),
                    d.vt_pool_lang.c_str(), vt.str(vt::STR_MSG_OFF).c_str());
        check(d.vt_pool_lang == (hu ? "hu" : "en") && seeder::lang() == (hu ? seeder::Lang::Hu : seeder::Lang::En),
              hu ? "magyar terminál → magyar pool és felület" : "nem magyar (vagy néma) terminál → angol pool és felület");
        check(vt.str(vt::STR_MSG_OFF) == (hu ? "VET\xC9S KI" : "SEEDING OFF"), "a terminálon a pool szövege a nyelvnek megfelelő");
        check(d.vt_language == (vt_lang == "-" ? "" : vt_lang), "a terminál nyelvkódja megérkezett (vagy nem küldött)");
    }
    {
        int n = 0;
        const int bad = keys_overflowing(vt, sk_px, skh_px, n);
        std::printf("       softkey képek: %d ellenőrizve, %d kilóg\n", n, bad);
        check(n > 20 && bad == 0, "minden softkey kép belefér a gombba");
    }
    {
        const auto d = seeder_app.diag();
        std::printf("       VT jelentett mérete: %u×%u, softkey %u×%u\n", d.vt_width, d.vt_height, d.vt_softkey_w,
                    d.vt_softkey_h);
    }

    if (mode == "safety" || mode == "ground") {
        // „Stop all implement operations” gomb egy másik eszközön (PGN 0xFD02)
        isobus::ShortcutButtonInterface stop_button(vt_cf, true);
        stop_button.initialize();
        using Stop = isobus::ShortcutButtonInterface::StopAllImplementOperationsState;
        auto sstep = [&] {
            step();
            stop_button.update();
        };
        auto srun = [&](int seconds) { wait_for([] { return false; }, sstep, seconds); };
        if (mode == "ground") {
            srun(2);
            check(!sowing(), "talajhajtás: a bekapcsoláskor már leengedett gép kuplungja old");
            auto lift_and_lower = [&] {
                hw.work_contact = false;
                srun(2);
                check(!sowing(), "talajhajtás: kiemelve old");
                hw.work_contact = true;
                srun(1);
            };
            lift_and_lower();
            check(sowing(), "talajhajtás: a leengedés indít, gomb nélkül");
            stop_button.set_stop_all_implement_operations_state(Stop::StopImplementOperations);
            check(wait_for([&] { return !sowing(); }, sstep, 1), "talajhajtás: a STOP gomb oldja a kuplungot");
            stop_button.set_stop_all_implement_operations_state(Stop::PermitAllImplementsToOperationOn);
            srun(3);
            check(!sowing(), "talajhajtás: a STOP elengedése nem indít");
            lift_and_lower();
            check(sowing(), "talajhajtás: kiemelés és leengedés után újra hajt");
        } else {
            srun(1);
            check(!sowing(), "bekapcsolás után nem indul magától");
            press(vt::K_MASTER);
            check(wait_for(sowing, sstep, 3), "START a terminálról: hajt");
            stop_button.set_stop_all_implement_operations_state(Stop::StopImplementOperations);
            check(wait_for([&] { return !sowing(); }, sstep, 1), "STOP gomb: leáll");
            press(vt::K_MASTER);
            srun(1);
            check(!sowing(), "nyomott STOP gomb mellett a START nem indít");
            stop_button.set_stop_all_implement_operations_state(Stop::PermitAllImplementsToOperationOn);
            srun(3);
            check(!sowing(), "a STOP elengedése nem indít");
            press(vt::K_MASTER);
            check(wait_for(sowing, sstep, 3), "új START: hajt");

            // TC: az 1. szakasz nyitva, a 2. zárva, majd a TC eltűnik
            using DDI = isobus::DataDescriptionIndex;
            check(wait_for([&] { return seeder_app.diag().tc_connected; }, sstep, 30), "TC kapcsolat");
            auto tc_sections = [&](std::uint32_t states) {
                tc.send_set_value(tc.client, static_cast<std::uint16_t>(DDI::SectionControlState), 2, 1);
                tc.send_set_value(tc.client, static_cast<std::uint16_t>(DDI::SetpointCondensedWorkState1_16), 2,
                                  static_cast<std::int32_t>(0xFFFFFFF0u | states));
            };
            auto sections = [&] {
                std::lock_guard<std::mutex> g(shared.lock);
                const auto &st = shared.core.status();
                return (st.section_on[0] ? 1 : 0) | (st.section_on[1] ? 2 : 0);
            };
            tc_sections(0x1u);
            check(wait_for([&] { return sections() == 1; }, sstep, 3), "TC: 1. szakasz nyitva, 2. zárva");
            tc_on = false;
            check(wait_for([&] { return !seeder_app.diag().tc_connected; }, sstep, 15), "a TC kiesése észlelve");
            srun(2);
            check(sections() == 1, "TC-kiesés: a zárt szakasz zárva marad, a nyitott nyitva");
            {
                std::lock_guard<std::mutex> g(shared.lock);
                check((shared.core.status().alarms_active >> static_cast<unsigned>(seeder::AlarmId::TcLost)) & 1u,
                      "TC-kiesés: riasztás");
            }
            tc_on = true;
            check(wait_for([&] { return seeder_app.diag().tc_connected; }, sstep, 40), "a TC visszatért");
            srun(1);
            tc_sections(0x5u);
            check(wait_for([&] { return sections() == 3; }, sstep, 3), "a visszatért TC mindkét szakaszt nyithatja");

            // terminál
            vt_on = false;
            check(wait_for([&] { return !sowing(); }, sstep, 8), "a terminál kiesése: leáll");
            vt_on = true;
            check(wait_for([&] { return seeder_app.diag().vt_connected; }, sstep, 60), "a terminál visszatért");
            srun(2);
            check(!sowing(), "a terminál visszatérése nem indít");

            // motoros leforgatás álló gépen: a gombot nyomva kell tartani
            {
                std::lock_guard<std::mutex> g(shared.lock);
                shared.core.set_param(seeder::P_sim_speed, 0);
                shared.core.crank_reset_count();
            }
            srun(1);
            int held = 0;
            auto hstep = [&] {
                if (held++ % 8 == 0) key_event(vt::K_CRANK_START, held == 1 ? Key::ButtonPressedOrLatched : Key::ButtonStillHeld);
                sstep();
            };
            check(wait_for(sowing, hstep, 3), "leforgatás: a nyomva tartott gomb forgatja a motort");
            stop_button.set_stop_all_implement_operations_state(Stop::StopImplementOperations);
            check(wait_for([&] { return !sowing(); }, hstep, 1), "leforgatás: a STOP gomb megállítja");
            stop_button.set_stop_all_implement_operations_state(Stop::PermitAllImplementsToOperationOn);
            check(!wait_for(sowing, hstep, 3), "leforgatás: a még nyomva tartott gomb nem indítja újra");
            key_event(vt::K_CRANK_START, Key::ButtonUnlatchedOrReleased);
            srun(1);
            held = 0;
            check(wait_for(sowing, hstep, 3), "leforgatás: új lenyomásra forog");
            key_event(vt::K_CRANK_START, Key::ButtonUnlatchedOrReleased);
            check(wait_for([&] { return !sowing(); }, sstep, 2), "leforgatás: elengedve megáll");
        }
        isobus::CANHardwareInterface::stop();
        std::printf("%s (%d hiba)\n", failures ? "SZIMULÁCIÓ: HIBA" : "SZIMULÁCIÓ: MINDEN RENDBEN", failures);
        std::fflush(stdout);
        std::_Exit(failures ? 1 : 0);
    }

    // --- VT: értékek frissülnek-e (elektromos hajtás: a kezelő indít)
    check(!sowing(), "a kapcsolat felépülése nem indítja a gépet");
    press(vt::K_MASTER);
    run(4);
    check(vt.number(vt::OUT_SPEED) == 80, "VT: sebesség = 8,0 km/h");
    check(vt.pointer(vt::OP_K_MASTER) == vt::PIC_K_MASTER[1], "VT: vetés BE softkey ikon");
    check(vt.pointer(vt::OP_METER1) == vt::PIC_METER[static_cast<int>(seeder::MeterView::Work)], "VT: 1. adagoló hajt");
    check(vt.pointer(vt::OP_MSG) == vt::STR_MSG_SOWING, "VT: állapotsor: VETÉS");
    check(!vt.hidden(vt::CONT_METER2), "VT: 2. adagoló látszik");
    check(vt.hidden(vt::CONT_PRESSURE), "VT: nyomásmérés (alapból kikapcsolva) rejtve");
    std::printf("       turbina a VT-n: %u 1/min, 1. adagoló: %u (×0,1 kg/ha)\n", vt.number(vt::OUT_FAN_RPM),
                vt.number(vt::OUT_ACT1));
    check(vt.number(vt::OUT_FAN_RPM) > 3000 && vt.number(vt::OUT_FAN_RPM) < 4000, "VT: turbina fordulat");

    // --- VT → ECU események: softkey (2. adagoló KI) és beviteli mező (előírt érték 1)
    auto ecu_cf = vt.working_set ? vt.working_set->get_control_function() : nullptr;
    check(ecu_cf != nullptr, "VT oldalon ismert az ECU");
    if (ecu_cf) {
        const std::uint16_t sk = vt::SK_MAIN[1][0];
        vt.send_soft_key_activation_message(isobus::VirtualTerminalBase::KeyActivationCode::ButtonPressedOrLatched,
                                            vt::K_METER2, sk, 2, ecu_cf);
        vt.send_soft_key_activation_message(isobus::VirtualTerminalBase::KeyActivationCode::ButtonUnlatchedOrReleased,
                                            vt::K_METER2, sk, 2, ecu_cf);
        const auto &rd = seeder::PARAMS[seeder::P_rate1];
        vt.send_change_numeric_value_message(rd.vt_input_id, static_cast<std::uint32_t>(std::lround(180.0f / rd.step)),
                                             ecu_cf);
        wait_for([] { return false; }, step, 2);
        std::lock_guard<std::mutex> g(shared.lock);
        check(!shared.core.status().meter[1].enabled, "softkey: 2. adagoló KI");
        check(std::abs(shared.core.settings().rate1 - 180.0f) < 0.01f, "beviteli mező: 1. előírt = 180 kg/ha");
        shared.core.set_meter(1, true);
    }
    wait_for([] { return false; }, step, 1);
    check(vt.pointer(vt::OP_K_METER2) == vt::PIC_K_METER2[1], "VT: 2. adagoló softkey ikon újra BE");

    // --- TC: DDOP és parancsok
    check(wait_for([&] { return seeder_app.diag().tc_connected; }, step, 40), "TC kapcsolat, DDOP aktiválva");
    std::printf("       DDOP méret: %zu bájt\n", tc.ddop_bytes);
    if (tc.client) {
        using DDI = isobus::DataDescriptionIndex;
        tc.send_set_value(tc.client, static_cast<std::uint16_t>(DDI::SectionControlState), 2, 1);
        // 1. szakasz BE, 2. KI (2 bit / szakasz, 01 = be, 00 = ki)
        tc.send_set_value(tc.client, static_cast<std::uint16_t>(DDI::SetpointCondensedWorkState1_16), 2,
                          static_cast<std::int32_t>(0xFFFFFFF0u | 0x1u));
        // TC-GEO: 1. adagoló 150 kg/ha (mg/m²: ×100)
        tc.send_set_value(tc.client, static_cast<std::uint16_t>(DDI::SetpointMassPerAreaApplicationRate), 1000, 15000);
    }
    wait_for([] { return false; }, step, 2);
    {
        std::lock_guard<std::mutex> g(shared.lock);
        const auto &st = shared.core.status();
        check(st.tc_section_auto, "TC-SEC: a TC parancsára a gép magától automatára vált (kezelői gomb nélkül)");
        check(st.section_on[0] && !st.section_on[1], "TC-SEC: 1. szakasz be, 2. ki");
        check(std::abs(st.meter[0].target_rate - 150.0f) < 0.01f, "TC-GEO: 1. adagoló előírt 150 kg/ha");
        check(std::abs(st.meter[1].target_rate - 200.0f) < 0.01f, "TC-GEO: a 2. adagoló a saját beállítását tartja");
    }
    wait_for([] { return false; }, step, 2);
    check(vt.pointer(vt::OP_K_SEC) == vt::PIC_K_SEC[1], "VT: TC-SEC softkey aktív");
    check(vt.pointer(vt::OP_METER2) != vt::PIC_METER[static_cast<int>(seeder::MeterView::Work)],
          "VT: a lekapcsolt szakasz adagolója nem hajt");

    // --- gépbeállítás változás → DDOP újratöltés
    const unsigned uploads_before = seeder_app.diag().ddop_uploads;
    {
        std::lock_guard<std::mutex> g(shared.lock);
        shared.core.set_param(seeder::P_meter_count, 1);
    }
    run(1);
    check(seeder_app.diag().ddop_uploads == uploads_before, "vetés közben a DDOP nem cserélődik");
    press(vt::K_MASTER);   // vetés KI
    check(wait_for([&] { return seeder_app.diag().ddop_uploads > uploads_before; }, step, 5), "megállás után új DDOP készül");
    check(wait_for([&] { return seeder_app.diag().ddop_uploads > uploads_before && seeder_app.diag().tc_connected; },
                   step, 40),
          "adagolószám változás után a DDOP újratöltődött");
    wait_for([] { return false; }, step, 2);
    check(vt.hidden(vt::CONT_METER2), "VT: 1 adagolónál a 2. rejtve");

    // --- külső kijelző (Proprietary A): képességek, gépállapot, szívverés, nyugták, lámpa, WiFi
    {
        std::array<std::uint8_t, 8> f{};
        check(wait_for([&] { return disp.count(EXTDISP_ID_CAPABILITIES) > 0 && disp.count(EXTDISP_ID_MACHINE_STATUS) > 2; },
                       step, 10),
              "kijelző: képességek és 200 ms-os gépállapot megérkezik");
        extdisp_capabilities_t caps{};
        check(disp.last(EXTDISP_ID_CAPABILITIES, f) && extdisp_decode_capabilities(f.data(), 8, &caps) == EXTDISP_OK &&
                  caps.machine_type == EXTDISP_MACHINE_SEEDER && caps.protocol_version == EXTDISP_PROTOCOL_VERSION &&
                  caps.feeder_count == 1 && (caps.features & EXTDISP_FEATURE_WIFI_SERVICE) &&
                  (caps.features & EXTDISP_FEATURE_MACHINE_CALIB) && caps.fw_major == 2,
              "kijelző: képességek = vetőgép, v1, 1 adagoló, WiFi szerviz, leforgatás");
        // szívverés 200 ms-onként
        auto hb_last = std::chrono::steady_clock::now();
        std::uint8_t hb_flags = 0;
        bool hb_on = true;
        auto dstep = [&] {
            if (hb_on && std::chrono::steady_clock::now() - hb_last >= 200ms) {
                hb_last = std::chrono::steady_clock::now();
                disp.heartbeat(hb_flags);
            }
            step();
        };
        check(wait_for([&] { return seeder_app.ext_display().connected(); }, dstep, 5), "kijelző: a szívverés él");
        {
            std::lock_guard<std::mutex> g(shared.lock);
            shared.core.set_param(seeder::P_lights_enable, 1);
            shared.core.set_param(seeder::P_work_sw, 1);
        }
        wait_for([] { return false; }, dstep, 1);   // új képességek (lámpák) legkésőbb 5 s múlva; itt nem várjuk ki
        extdisp_light_command_t lc{1, EXTDISP_LIGHT_TOGGLE};
        std::uint8_t cmd[8];
        extdisp_encode_light_command(&lc, cmd);
        disp.clear();
        disp.send(cmd);
        extdisp_ack_t a{};
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_LIGHT_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_OK,
              "kijelző: 1. lámpa kapcsolás → nyugta rendben");
        {
            std::lock_guard<std::mutex> g(shared.lock);
            check(shared.core.status().lamp[0] && shared.core.outputs().lamp_level[0], "kijelző: az 1. lámpa kimenete BE");
        }
        check(wait_for([&] {
                  extdisp_machine_status_t ms{};
                  return disp.last(EXTDISP_ID_MACHINE_STATUS, f) && extdisp_decode_machine_status(f.data(), 8, &ms) == EXTDISP_OK &&
                         (ms.flags & EXTDISP_ST_FLAG_LIGHT1);
              }, dstep, 2),
              "kijelző: a gépállapot jelzi a lámpát");
        check(wait_for([&] { return vt.pointer(vt::OP_LAMP1) == vt::PIC_LAMP_S[1]; }, dstep, 2), "VT: a lámpa a VT-n is BE");
        // hibás adat: 3. lámpa
        const std::uint8_t bad[8] = {EXTDISP_ID_LIGHT_COMMAND, 3, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        disp.clear();
        disp.send(bad);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_LIGHT_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_BAD_DATA,
              "kijelző: érvénytelen lámpa → hibás adat");
        // WiFi: a szimulált gép lent van (munkakapcsoló aktív) → tiltva, ok 2
        extdisp_wifi_command_t wc{EXTDISP_WIFI_CMD_ON};
        extdisp_encode_wifi_command(&wc, cmd);
        disp.clear();
        disp.send(cmd);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_WIFI_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_INHIBITED &&
                  a.inhibit_reason == EXTDISP_INHIBIT_WORK_SWITCH,
              "kijelző: WiFi aktív munkakapcsolónál → tiltva (ok 2)");
        {
            std::lock_guard<std::mutex> g(shared.lock);
            shared.core.set_param(seeder::P_work_sw, 0);
        }
        wait_for([] { return false; }, dstep, 1);
        disp.clear();
        disp.send(cmd);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_WIFI_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_OK &&
                  seeder_app.wifi().on(),
              "kijelző: WiFi BE → nyugta rendben");
        extdisp_wifi_status_t ws{};
        check(wait_for([&] { return disp.last(EXTDISP_ID_WIFI_STATUS, f) && extdisp_decode_wifi_status(f.data(), 8, &ws) == EXTDISP_OK &&
                                    ws.state == EXTDISP_WIFI_ON && ws.minutes_left == 20; }, dstep, 3),
              "kijelző: WiFi állapot (0xC0) 20 perccel");
        wait_for([] { return false; }, dstep, 1);
        check(!vt.hidden(vt::CONT_WIFI), "VT: WiFi ikon a főképernyőn");
        // leforgatás: a főképernyőn nincs leforgatás-állapot, a leforgatás képernyőn 200 ms-onként jön
        check(disp.count(EXTDISP_ID_CALIB_STATUS) == 0, "kijelző: főképernyőn nincs 0x90");
        disp.screen = EXTDISP_SCREEN_CALIB;
        disp.clear();
        check(wait_for([&] { return disp.count(EXTDISP_ID_CALIB_STATUS) >= 3 && disp.count(EXTDISP_ID_CALIB_RESULT) >= 3 &&
                                    disp.count(EXTDISP_ID_CALIB_WEIGHT_ITEM) >= 3 && disp.count(EXTDISP_ID_CALIB_SAVED) >= 1; },
                       dstep, 3),
              "kijelző: leforgatás képernyőn 0x90 / 0x91 / 0x93 / 0x94 megérkezik");
        extdisp_calib_command_t cc{EXTDISP_CALIB_ACT_ADD_WEIGHT, 0, 1250};
        extdisp_encode_calib_command(&cc, cmd);
        disp.clear();
        disp.send(cmd);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_CALIB_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_OK,
              "kijelző: részmérés hozzáadása → nyugta rendben");
        extdisp_calib_status_t cst{};
        check(wait_for([&] { return disp.last(EXTDISP_ID_CALIB_STATUS, f) && extdisp_decode_calib_status(f.data(), 8, &cst) == EXTDISP_OK &&
                                    cst.weight_count == 1; }, dstep, 3),
              "kijelző: a részmérés a 0x90-ben is látszik");
        {
            std::lock_guard<std::mutex> g(shared.lock);
            check(shared.core.status().crank.weight_count == 1, "a részmérés a mag (VT / web) listáján");
        }
        cc = {EXTDISP_CALIB_ACT_DELETE_WEIGHT, 5, 0};
        extdisp_encode_calib_command(&cc, cmd);
        disp.clear();
        disp.send(cmd);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_CALIB_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_INHIBITED &&
                  a.inhibit_reason == EXTDISP_INHIBIT_BAD_PARAM,
              "kijelző: nem létező tétel törlése → tiltva (ok 6)");
        cc = {EXTDISP_CALIB_ACT_DELETE_WEIGHT, EXTDISP_CALIB_DELETE_ALL, 0};
        extdisp_encode_calib_command(&cc, cmd);
        disp.clear();
        disp.send(cmd);
        check(wait_for([&] { return disp.ack_for(EXTDISP_ID_CALIB_COMMAND, a); }, dstep, 3) && a.result == EXTDISP_ACK_OK,
              "kijelző: minden részmérés törlése");
        disp.screen = EXTDISP_SCREEN_MAIN;
        // STOP gomb a szívverésben
        hb_flags = EXTDISP_HB_FLAG_STOP;
        check(wait_for([&] {
                  std::lock_guard<std::mutex> g(shared.lock);
                  return shared.core.external_stop();
              }, dstep, 3),
              "kijelző: a STOP gomb eljut a vezérlőmagig");
        hb_flags = 0;
        // a szívverés kimarad: 1 s után a kapcsolat elveszett, a STOP elengedettnek számít
        hb_on = false;
        check(wait_for([&] { return !seeder_app.ext_display().connected(); }, dstep, 3), "kijelző: 1 s szívverés-kimaradás észlelve");
        check(wait_for([&] {
                  std::lock_guard<std::mutex> g(shared.lock);
                  return !shared.core.external_stop();
              }, dstep, 1),
              "kijelző: kapcsolat nélkül nincs STOP");
    }

    // --- nyelvváltás a terminálon: magyar → német → a VT kapcsolat az angol poollal újraindul
    if (vt_lang == "hu") {
        vt.parsed = false;
        vt.get_language_command_interface().set_language_code("de");
        vt.get_language_command_interface().set_country_code("DE");
        vt.get_language_command_interface().send_language_command();
        check(wait_for([&] { return seeder_app.diag().vt_pool_lang == "en"; }, step, 5),
              "nyelvváltás (hu → de): az ECU angol poolra vált");
        check(wait_for([&] { return vt.parsed && seeder_app.diag().vt_connected; }, step, 90),
              "nyelvváltás: újracsatlakozás, az angol pool feltöltve");
        wait_for([] { return false; }, step, 2);
        check(vt.str(vt::STR_MSG_OFF) == "SEEDING OFF" && seeder::lang() == seeder::Lang::En,
              "nyelvváltás: angol felirat a terminálon, angol felület");
        check(vt.number(vt::OUT_SPEED) == 80, "nyelvváltás után a VT értékei frissülnek");
    }

    const auto d = seeder_app.diag();
    std::printf("\nVT parancsok: %u elküldve, %u sikertelen\n", d.vt_cmd_sent, d.vt_cmd_failed);
    isobus::CANHardwareInterface::stop();
    std::printf("%s (%d hiba)\n", failures ? "SZIMULÁCIÓ: HIBA" : "SZIMULÁCIÓ: MINDEN RENDBEN", failures);
    std::cout.flush();
    std::fflush(stdout);
    std::_Exit(failures ? 1 : 0); // a könyvtár háttérszálai miatt gyors kilépés
}
