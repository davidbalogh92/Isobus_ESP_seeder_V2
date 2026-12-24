// Vetőgép ISOBUS vezérlő – Waveshare ESP32-S3-ETH-8DI-8RO-C
//
// Accord-típusú (térfogatos adagolós) vetőgép: 1–2 adagoló talajhajtással + elektromágneses
// kuplunggal vagy elektromos motorral, turbinafigyelés, tartályszint, munkakapcsoló, TC-SEC/GEO,
// kiegészítők (lámpák, terelőszelep, lenyomatási nyomás, olajhűtés, mérleg).
#include "aog_net.hpp"
#include "board.hpp"
#include "io.hpp"
#include "storage.hpp"
#include "web.hpp"

#include "keya.hpp"
#include "seeder_app.hpp"
#include "seeder/vt_ids.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/can_hardware_plugin.hpp"
#include "isobus/isobus/can_stack_logger.hpp"

#include "driver/twai.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdint>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <shared_mutex>

// a VT object pool két nyelven (azonos objektumazonosítókkal): magyar és angol
extern "C" const std::uint8_t pool_start[] asm("_binary_object_pool_iop_start");
extern "C" const std::uint8_t pool_end[] asm("_binary_object_pool_iop_end");
extern "C" const std::uint8_t pool_en_start[] asm("_binary_object_pool_en_iop_start");
extern "C" const std::uint8_t pool_en_end[] asm("_binary_object_pool_en_iop_end");

namespace {
class WebLogger final : public isobus::CANStackLogger {
public:
    void sink_CAN_stack_log(LoggingLevel level, const std::string &text) override {
        const char *lv = level >= LoggingLevel::Error ? "ERROR" : (level == LoggingLevel::Warning ? "WARN" : "INFO");
        web::log(lv, "ISOBUS: %.140s", text.c_str());
    }
};
WebLogger stack_logger;

app::Shared shared;
std::unique_ptr<app::SeederApp> isobus_app;
std::atomic<app::SeederApp *> keya_sink{nullptr};   // a CAN olvasó szálnak (az alkalmazás később jön létre)

/// TWAI meghajtó a közös buszra: a 29 bites (ISOBUS) kereteket az AgIsoStack kapja, a 11 bitesek
/// (Keya CAN-motorok) közvetlenül az alkalmazáshoz mennek. A Keya beállító módhoz a sebesség
/// futás közben váltható (250 / 500 kbit/s) – ekkor a meghajtót a kizárólagos zár alatt újratelepítjük.
class SplitTwai final : public isobus::CANHardwarePlugin {
public:
    SplitTwai() {
        general_ = TWAI_GENERAL_CONFIG_DEFAULT(static_cast<gpio_num_t>(board::CAN_TX_GPIO),
                                               static_cast<gpio_num_t>(board::CAN_RX_GPIO), TWAI_MODE_NORMAL);
        general_.rx_queue_len = 64;
        general_.tx_queue_len = 32;
        timing_ = TWAI_TIMING_CONFIG_250KBITS();
        filter_ = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    }
    std::string get_name() const override { return "TWAI+Keya"; }
    bool get_is_valid() const override {
        twai_status_info_t st;
        return twai_get_status_info(&st) == ESP_OK && st.state == TWAI_STATE_RUNNING;
    }
    void open() override {
        std::unique_lock<std::shared_mutex> g(mx_);
        install();
    }
    void close() override {
        std::unique_lock<std::shared_mutex> g(mx_);
        uninstall();
    }
    bool read_frame(isobus::CANMessageFrame &f) override {
        for (;;) {
            twai_message_t m{};
            {
                std::shared_lock<std::shared_mutex> g(mx_);
                if (!installed_ || twai_receive(&m, pdMS_TO_TICKS(5)) != ESP_OK) {
                    if (!installed_) vTaskDelay(pdMS_TO_TICKS(5));
                    return false;
                }
            }
            if (m.rtr) continue;
            if (!m.extd) {   // 11 bites: Keya
                if (auto *a = keya_sink.load()) a->on_can_frame(m.identifier, m.data, m.data_length_code);
                continue;
            }
            if (kbps_ != 250) continue;   // beállító módban az ISOBUS-t nem etetjük
            f.identifier = m.identifier;
            f.isExtendedFrame = true;
            f.dataLength = m.data_length_code > 8 ? 8 : m.data_length_code;
            std::memcpy(f.data, m.data, f.dataLength);
            return true;
        }
    }
    bool write_frame(const isobus::CANMessageFrame &f) override {
        if (kbps_ != 250) return false;   // beállító mód: az ISOBUS hallgat
        return tx(f.identifier, f.isExtendedFrame, f.data, f.dataLength, 10);
    }
    bool tx(std::uint32_t id, bool ext, const std::uint8_t *d, std::uint8_t len, int timeout_ms) {
        twai_message_t m{};
        m.identifier = id;
        m.extd = ext ? 1 : 0;
        m.data_length_code = len > 8 ? 8 : len;
        if (d && m.data_length_code) std::memcpy(m.data, d, m.data_length_code);
        std::shared_lock<std::shared_mutex> g(mx_);
        return installed_ && twai_transmit(&m, pdMS_TO_TICKS(timeout_ms)) == ESP_OK;
    }
    bool set_bitrate(int kbps) {
        std::unique_lock<std::shared_mutex> g(mx_);
        uninstall();
        const twai_timing_config_t t500 = TWAI_TIMING_CONFIG_500KBITS();
        const twai_timing_config_t t250 = TWAI_TIMING_CONFIG_250KBITS();
        timing_ = kbps == 500 ? t500 : t250;
        kbps_ = kbps == 500 ? 500 : 250;
        return install();
    }
    int bitrate() const { return kbps_; }

private:
    bool install() {
        if (installed_) return true;
        if (twai_driver_install(&general_, &timing_, &filter_) != ESP_OK) return false;
        if (twai_start() != ESP_OK) {
            twai_driver_uninstall();
            return false;
        }
        installed_ = true;
        return true;
    }
    void uninstall() {
        if (!installed_) return;
        twai_stop();
        twai_driver_uninstall();
        installed_ = false;
    }
    twai_general_config_t general_;
    twai_timing_config_t timing_;
    twai_filter_config_t filter_;
    std::shared_mutex mx_;
    bool installed_ = false;
    std::atomic<int> kbps_{250};
};

const char *twai_state_name(twai_state_t s) {
    switch (s) {
    case TWAI_STATE_STOPPED: return "STOPPED";
    case TWAI_STATE_RUNNING: return "RUNNING";
    case TWAI_STATE_BUS_OFF: return "BUS_OFF";
    case TWAI_STATE_RECOVERING: return "RECOVERING";
    default: return "UNKNOWN";
    }
}
constexpr float CYCLE_S = 0.02f;   // 20 ms vezérlési ciklus (motorszabályzás, kuplungok)
constexpr int BUS_MS = 2;          // a buszt ennyi időnként szolgáljuk ki (VT / TC állapotgép, képernyőparancsok)
} // namespace

extern "C" void app_main() {
    web::init_log();
    web::log("INFO", "Vetőgép-vezérlő indul – %s", board::NAME);
    {   // az előző leállás oka (összeomlás után a naplóban és a soros konzolon látszik)
        const esp_reset_reason_t rr = esp_reset_reason();
        const char *why = rr == ESP_RST_POWERON ? "bekapcsolás" : rr == ESP_RST_SW ? "szoftveres újraindítás"
                        : rr == ESP_RST_PANIC ? "ÖSSZEOMLÁS (panic)" : rr == ESP_RST_INT_WDT ? "ÖSSZEOMLÁS (megszakítás-watchdog)"
                        : rr == ESP_RST_TASK_WDT ? "ÖSSZEOMLÁS (taszk-watchdog)" : rr == ESP_RST_WDT ? "watchdog"
                        : rr == ESP_RST_BROWNOUT ? "tápfeszültség-esés (brownout)" : "egyéb";
        web::log(rr == ESP_RST_POWERON || rr == ESP_RST_SW ? "INFO" : "WARN", "Előző leállás oka: %s (%d)", why,
                 static_cast<int>(rr));
    }

    // --- beállítások és tartós adatok
    if (!storage::init()) web::log("ERROR", "NVS inicializálás sikertelen");
    seeder::Settings settings;
    seeder::Persistent persistent;
    const bool had_settings = storage::load_settings(settings);
    const bool had_persistent = storage::load_persistent(persistent);
    web::log("INFO", "Beállítások: %s, számlálók: %s", had_settings ? "betöltve" : "alapértékek",
             had_persistent ? "betöltve" : "új");
    {   // gépprofil (feltöltött beállítási táblázat)
        const std::string csv = storage::load_profile();
        std::unique_ptr<seeder::chart::Table> t(new seeder::chart::Table());   // ~10 kB: nem a vermen
        std::string err;
        if (!csv.empty()) {
            if (seeder::chart::parse_csv(csv, *t, err)) {
                seeder::chart::set_table(*t);
                web::log("INFO", "Gépprofil: %s (%d növény)", t->machine, t->ncrop);
            } else {
                web::log("ERROR", "Gépprofil hibás, beépített táblázat: %s", err.c_str());
            }
        }
    }
    shared.save_profile = [](const std::string &csv) { return storage::save_profile(csv); };
    shared.core.load(settings, persistent);

    // --- gép I/O (a kimenetek az első vezérlési ciklusig nincsenek meghajtva)
    if (!io::init()) web::log("ERROR", "I/O inicializálási hiba");

    // --- Wi-Fi + web (a hálózati hiba nem állítja meg a vezérlést)
    const bool wifi_ok = web::start(&shared, nullptr, settings.wifi_pass);
    if (!wifi_ok) web::log("ERROR", "Wi-Fi / web indítás sikertelen");
    // --- Ethernet + AgOpenGPS (csak Ethernetes panelen)
    if (board::HAS_ETH && !aognet::start(&shared, settings)) web::log("WARN", "Ethernet nem indult");

    // --- CAN (250 kbit/s ISOBUS)
    // a 11 bites (Keya) kereteket a meghajtó maga választja le, lásd SplitTwai
    auto driver = std::make_shared<SplitTwai>();
    isobus::CANStackLogger::set_can_stack_logger_sink(&stack_logger);
    isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Warning);
    isobus::CANHardwareInterface::set_number_of_can_channels(1);
    isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, driver);
    web::HwDiag hwd;
    hwd.can_started = isobus::CANHardwareInterface::start() && driver->get_is_valid();
    hwd.pool_size = static_cast<std::uint32_t>(pool_end - pool_start);
    web::log(hwd.can_started ? "INFO" : "ERROR", "CAN (TX GPIO%d, RX GPIO%d): %s", board::CAN_TX_GPIO,
             board::CAN_RX_GPIO, hwd.can_started ? "fut" : "NEM indult");
    const auto pool_en_size = static_cast<std::uint32_t>(pool_en_end - pool_en_start);
    web::log("INFO", "Object pool: magyar %lu bájt (%s), angol %lu bájt (%s)", static_cast<unsigned long>(hwd.pool_size),
             vt::POOL_VERSION_HU, static_cast<unsigned long>(pool_en_size), vt::POOL_VERSION_EN);

    isobus_app = std::make_unique<app::SeederApp>(shared);
    {   // a MAC-cím panelenként egyedi: ebből lesz a NAME azonosítószáma (21 bit), így két vetőgép is lehet egy buszon
        std::uint8_t mac[6] = {};
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        char serial[13];
        std::snprintf(serial, sizeof(serial), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        isobus_app->set_unit((static_cast<std::uint32_t>(mac[3]) << 16) | (static_cast<std::uint32_t>(mac[4]) << 8) | mac[5],
                             serial, board::HARDWARE_ID);
    }
    isobus_app->set_board_has_scale(board::HX711_DATA >= 0);   // RCv1.7: nincs mérleg
    isobus_app->set_can_sender([driver](std::uint32_t id, const std::uint8_t *d, std::uint8_t len) {
        return driver->tx(id, false, d, len, 0);   // a vezérlési ciklus nem várhat
    });
    isobus_app->keya().set_rebaud([driver](int kbps) {
        const bool ok = driver->set_bitrate(kbps);
        web::log(ok ? "WARN" : "ERROR", "CAN sebesség: %d kbit/s%s", kbps, ok ? "" : " – HIBA");
        return ok;
    });
    keya_sink = isobus_app.get();
    // WiFi szerviz mód: alapból KI; a rádiót a szolgáltatás kapcsolja
    isobus_app->wifi().set_driver([](bool on) { web::wifi_set(on); });
    isobus_app->set_aux_storage([] { return storage::load_aux(); },
                                [](const std::vector<std::uint8_t> &b) {
                                    const bool ok = storage::save_aux(b);
                                    web::log(ok ? "INFO" : "ERROR", "AUX-N hozzárendelés mentése: %s", ok ? "OK" : "hiba");
                                    return ok;
                                });
    if (hwd.can_started) {
        if (!isobus_app->start(0, {pool_start, hwd.pool_size}, {pool_en_start, pool_en_size}))
            web::log("ERROR", "ISOBUS alkalmazás indítás hiba");
    }
    web::attach_isobus(isobus_app.get());
    if (wifi_ok) web::confirm_running_firmware();
    web::log("INFO", "Indulás kész. Szabad belső RAM: %u B (legnagyobb blokk %u B), PSRAM: %u kB",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));

    // --- vezérlési ciklus
    TickType_t wake = xTaskGetTickCount();
    float settings_save_timer = 0.0f;
    unsigned tick = 0;
    seeder::Settings cur = settings;
    seeder::aog::PaintState paint;
    // vészbekapcsolás: a leforgató gomb (IN8) bekapcsoláskor 3 s-ig nyomva tartva → WiFi szerviz mód BE.
    // Amíg a gombot az indulás után egyszer el nem engedték, a magnak elengedettnek jelezzük (ne induljon
    // motoros leforgatás a nyomva tartás alatt).
    bool boot_hold = true;          // a gomb az indulás óta folyamatosan nyomva (vagy még nem néztük)
    bool boot_hold_done = false;
    float boot_hold_s = 0.0f;
    for (;;) {
        for (int ms = BUS_MS; ms < static_cast<int>(CYCLE_S * 1000.0f); ms += BUS_MS) {
            vTaskDelayUntil(&wake, pdMS_TO_TICKS(BUS_MS));
            isobus_app->poll();
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(BUS_MS));
        app::HwInputs hw = io::read(cur);
        if (boot_hold) {
            if (!hw.crank_button) {
                boot_hold = false;   // elengedték (vagy nem is nyomták): normál működés
            } else {
                boot_hold_s += CYCLE_S;
                if (!boot_hold_done && boot_hold_s >= 3.0f) {
                    boot_hold_done = true;
                    web::log("WARN", "Leforgató gomb bekapcsoláskor nyomva tartva: WiFi szerviz mód");
                    isobus_app->wifi_request(true, app::WifiService::Source::Input);
                }
                hw.crank_button = false;
            }
        }
        if (tick % 25 == 0) isobus_app->set_wifi_clients(web::wifi_clients());
        isobus_app->set_ota_running(web::ota_running());
        if (board::HAS_ETH) aognet::exchange(cur, paint, hw);
        isobus_app->update(CYCLE_S, hw);

        // kimenetek + mentések (beállítás: 2 s késleltetéssel, hogy a gyors egymás utáni módosítás egyszer íródjon)
        bool save_settings = false, save_persist = false;
        seeder::Outputs out;
        seeder::Persistent p_copy;
        {
            std::lock_guard<std::mutex> g(shared.lock);
            out = shared.core.outputs();
            cur = shared.core.settings();
            // AgOpenGPS festés: főkapcsoló = gép lent és vet; automata (zöld) vagy kézi (sárga) szakaszok
            const seeder::Status &st = shared.core.status();
            paint.enabled = cur.aog_enable && cur.aog_paint;
            paint.work = st.master && st.work_down;
            paint.mode = (cur.sec_src == 2 && st.sec_auto_req) ? 0 : cur.aog_paint_mode;
            paint.sections = st.section_count;
            paint.on_mask = static_cast<std::uint16_t>((st.section_on[0] ? 1u : 0u) | (st.section_on[1] ? 2u : 0u));
            if (shared.core.settings_dirty) {
                settings_save_timer += CYCLE_S;
                if (settings_save_timer >= 2.0f) {
                    shared.core.settings_dirty = false;
                    settings_save_timer = 0.0f;
                    save_settings = true;
                }
            }
            if (shared.core.persistent_dirty) {
                shared.core.persistent_dirty = false;
                save_persist = true;
                p_copy = shared.core.persistent();
            }
        }
        io::apply(out, cur);
        if (save_settings) {
            if (storage::save_settings(cur)) ++hwd.saves_settings;
            else web::log("ERROR", "Beállítások mentése sikertelen");
        }
        if (save_persist) {
            if (storage::save_persistent(p_copy)) ++hwd.saves_persistent;
            else web::log("ERROR", "Számlálók mentése sikertelen");
        }
        if (web::factory_reset_requested()) {
            storage::factory_reset();
            web::log("WARN", "Gyári beállítások visszaállítva, újraindítás");
            vTaskDelay(pdMS_TO_TICKS(500));
            esp_restart();
        }

        // diagnosztika másodpercenként
        if (++tick % 50 == 0) {
            twai_status_info_t st{};
            if (twai_get_status_info(&st) == ESP_OK) {
                hwd.can_state = twai_state_name(st.state);
                hwd.tec = st.tx_error_counter;
                hwd.rec = st.rx_error_counter;
                hwd.bus_errors = st.bus_error_count;
                hwd.tx_failed = st.tx_failed_count;
                hwd.rx_missed = st.rx_missed_count;
                if (st.state == TWAI_STATE_BUS_OFF) {
                    web::log("ERROR", "CAN BUS_OFF – helyreállítás");
                    twai_initiate_recovery();
                } else if (st.state == TWAI_STATE_STOPPED && hwd.can_started && !isobus_app->keya().setup_busy()) {
                    twai_start();   // a helyreállítás után újraindítjuk
                }
            }
            hwd.free_heap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
            hwd.min_free_heap = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
            hwd.io_json = io::diag_json();
            if (board::HAS_ETH) hwd.aog_json = aognet::diag_json();
            web::update_hw(hwd);
        }
    }
}
