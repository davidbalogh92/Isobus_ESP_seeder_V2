#pragma once
// ISOBUS alkalmazásréteg: összeköti a vezérlőmagot (seeder::Seeder) a VT-vel (kezelőfelület),
// a Task Controllerrel (TC-BAS/SEC/GEO) és az ISOBUS sebességüzenetekkel.
// Hordozható: ESP32-n (TWAI) és PC-n (virtuális CAN, szimuláció) is ugyanez a kód fut.
#include "seeder/i18n.hpp"
#include "seeder/seeder.hpp"
#include "ext_display.hpp"
#include "wifi_service.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace isobus {
class InternalControlFunction;
class PartneredControlFunction;
class VirtualTerminalClient;
class SpeedMessagesInterface;
class NMEA2000MessageInterface;
} // namespace isobus

namespace app {
class AuxVtClient;

/// A vezérlőmag és zárja: minden szál (vezérlés, VT események, web) ezen keresztül éri el.
struct Shared {
    std::mutex lock;
    seeder::Seeder core;
    /// gépprofil (CSV) tartós mentése; üres: nem menthető (PC demó). Üres szöveg = beépített táblázat.
    std::function<bool(const std::string &csv)> save_profile;
};

/// Pillanatkép a kijelzéshez (zár nélkül dolgozható fel).
struct Snapshot {
    seeder::Status st;
    seeder::Settings set;
    seeder::Persistent per;
    seeder::Outputs out;
    // WiFi szerviz mód és külső kijelző (alkalmazásszintű állapot)
    std::uint8_t wifi_state = 0;          ///< 0 ki, 1 be, 2 kliens csatlakozva, 3 OTA fut
    std::uint16_t wifi_minutes = 0;       ///< a tétlenségi lekapcsolásig hátralévő perc
    bool ext_connected = false;           ///< a külső kijelző szívverése él
};

/// egy beágyazott VT object pool (nyelvenként egy: magyar, angol és orosz, azonos objektumazonosítókkal)
struct PoolImage {
    const std::uint8_t *data = nullptr;
    std::uint32_t size = 0;
};

struct IsobusDiag {
    bool address_claimed = false;
    int address = -1;
    bool vt_found = false;
    bool vt_connected = false;
    unsigned vt_width = 0, vt_height = 0;
    unsigned vt_softkey_w = 0, vt_softkey_h = 0;
    unsigned vt_phys_keys = 0, vt_virt_keys = 0;
    int vt_version = 0;
    bool tc_found = false;
    bool tc_connected = false;
    unsigned ddop_uploads = 0;
    unsigned vt_cmd_sent = 0, vt_cmd_failed = 0;
    std::string page = "-";
    bool started = false;
    float start_in_s = 0.0f;       ///< késleltetett indulásig hátralévő idő
    unsigned announces = 0;        ///< ismételt címbejelentések (terminál keresése)
    unsigned reconnects = 0;       ///< VT/TC újracsatlakozások
    std::string vt_language;       ///< a terminál nyelvkódja (Language Command), "" = nem küldött
    bool vt_pool_ready = false;    ///< a VT kliens elindult (a nyelv eldőlt, a pool regisztrálva)
    std::string vt_pool_lang;      ///< a terminálra töltött pool nyelve ("hu" / "en")
};

/// Egy ciklus hardveres bemenetei (az ESP réteg vagy a szimulátor tölti ki).
struct HwInputs {
    seeder::PulseSample wheel, fan, meter[seeder::MAX_METERS];
    bool work_contact = false;
    bool hopper_contact[2] = {false, false};
    float pressure_v = -1.0f;
    float temp_c[2] = {-300.0f, -300.0f};
    bool scale_valid = false;
    float scale_raw = 0.0f;
    bool tscale_valid = false;         ///< tartálymérleg (NAU7802)
    float tscale_raw = 0.0f;
    bool crank_button = false;
    // AgOpenGPS (UDP) – az ESP hálózati rétege tölti ki
    seeder::IsobusSpeedValue aog_speed;
    seeder::AogInput aog;
};

class VtUi;
class TcLink;
class VirtualScreen;
class AuxN;
class KeyaBus;

class SeederApp {
public:
    explicit SeederApp(Shared &shared);
    ~SeederApp();

    /// AUX-N (joystick) hozzárendelések tárolása – a start() előtt adandó meg (ESP: NVS blob).
    void set_aux_storage(std::function<std::vector<std::uint8_t>()> load,
                         std::function<bool(const std::vector<std::uint8_t> &)> save);
    /// AUX-N diagnosztika (JSON objektum).
    std::string aux_json() const;
    /// Keya CAN-motorok: keretküldő (az ESP réteg adja: 11 bites keret a közös CAN-en)
    void set_can_sender(std::function<bool(std::uint32_t, const std::uint8_t *, std::uint8_t)> send);
    /// Bejövő 11 bites keret (a CAN olvasó szálból). true: a Keya meghajtóé volt.
    bool on_can_frame(std::uint32_t id, const std::uint8_t *data, std::uint8_t len);
    std::string keya_json() const;
    KeyaBus &keya() { return *keya_; }
    /// WiFi szerviz mód (alapból KI). A rádiót az ESP réteg kapcsolja a set_driver()-rel.
    WifiService &wifi() { return *wifi_; }
    /// kezelői WiFi kérés (VT, kijelző, web, bemenet): visszajelzés az állapotsorba
    WifiService::Result wifi_request(bool on, WifiService::Source src);
    /// az ESP réteg jelenti: csatlakozott WiFi kliensek száma, fut-e OTA (szálbiztos)
    void set_wifi_clients(int n) { wifi_clients_ = n; }
    void set_ota_running(bool on) { ota_running_ = on; }
    /// külső kijelző diagnosztika (JSON objektum)
    std::string ext_display_json() const;
    ExtDisplay &ext_display() { return *ext_; }
    /// a kijelzőnek küldendő gépállapot egy pillanatképből (a mérleg stabilitásához ciklusonként hívandó)
    ExtDisplayMachine ext_display_machine(const Snapshot &snap, std::uint32_t now_ms);
    void update_aux_labels(const Snapshot &snap);
    /// a panelen van-e mérlegbemenet (HX711); RCv1.7-en nincs → a kijelző nem kap mérleg-funkciót
    void set_board_has_scale(bool on) { board_scale_ = on; }
    /// AUX-N bemenet közvetlenül (teszt / szimuláció): funkció objektum, value1.
    bool aux_input(std::uint16_t function, std::uint16_t value1);

    /// Indítás a CAN hardver elindítása után.
    /// @param hu, en, ru  a beágyazott object poolok (élettartamuk végig érvényes kell legyen). A terminálra a
    ///                    felület nyelvének megfelelő kerül (lásd vt_language_step).
    bool start(std::uint8_t can_channel, PoolImage hu, PoolImage en, PoolImage ru);
    /// a felület nyelvének megfelelő pool (a web / Windows-program virtuális terminálja is ezt rajzolja)
    PoolImage active_pool() const { return pools_[pool_index(seeder::lang())]; }
    /// a nyelv sorszáma a poolok / POOL_TABLES tömbben (0 magyar, 1 angol, 2 orosz)
    static constexpr std::size_t pool_index(seeder::Lang l) {
        return l == seeder::Lang::En ? 1u : l == seeder::Lang::Ru ? 2u : 0u;
    }
    static const char *pool_version(seeder::Lang l);

    /// Vezérlési ciklus (pl. 20–50 ms). Zárolja a magot.
    void update(float dt_s, const HwInputs &hw);

    IsobusDiag diag() const;

    /// Kézi újracsatlakozás (web): címbejelentés + VT és TC kapcsolat újrakezdése. Szálbiztos.
    void request_reconnect() { reconnect_req_ = true; }

    /// Virtuális terminál (Windows-program): a képernyő állapota JSON-ban (szálbiztos).
    std::string virtual_vt_json() const;
    /// Virtuális terminál esemény: kind "key" | "button" | "num" | "aux" (AUX-N próba: value = value1); act: 0 elengedve, 1 lenyomva, 2 tartva, 3 megszakítva.
    bool virtual_vt_event(const std::string &kind, std::uint16_t id, std::uint8_t act, std::uint32_t value);

private:
    seeder::IsobusSpeeds read_speeds();
    bool do_start();
    /// A felület nyelve és a terminálra töltött pool: a „Nyelv” beállítás (ui_lang: 0 automatikus, 1 magyar,
    /// 2 angol, 3 orosz) és a terminál Language Command üzenete szerint. Automatikusnál a VT kliens csak akkor
    /// indul, ha a terminál nyelve ismert (magyar → magyar pool, orosz → orosz pool, más → angol), vagy
    /// LANG_WAIT_S alatt nem küldött nyelvet (→ angol). Később érkező / változó nyelvnél a VT kapcsolat az új
    /// poollal újraindul.
    void vt_language_step(float dt_s, int ui_lang);
    void vt_begin(seeder::Lang l);
    void vt_switch(seeder::Lang l);
    void announce();
    void watchdog(float dt_s, int retry_s);

    Shared &shared_;
    std::shared_ptr<isobus::InternalControlFunction> ecu_;
    std::shared_ptr<isobus::PartneredControlFunction> vt_partner_;
    std::shared_ptr<isobus::PartneredControlFunction> tc_partner_;
    std::shared_ptr<app::AuxVtClient> vt_;
    std::unique_ptr<VtUi> ui_;
    std::unique_ptr<VtUi> vui_;            ///< virtuális terminál (CAN nélkül is fut)
    std::unique_ptr<AuxN> aux_;            ///< AUX-N funkciók (joystick)
    std::unique_ptr<KeyaBus> keya_;        ///< Keya CAN-motorok
    std::unique_ptr<WifiService> wifi_;    ///< WiFi szerviz mód
    std::unique_ptr<ExtDisplay> ext_;      ///< külső kijelző (Proprietary A)
    std::shared_ptr<isobus::PartneredControlFunction> display_partner_;
    std::atomic<int> wifi_clients_{0};
    std::atomic<bool> ota_running_{false};
    void update_ext_display(const Snapshot &snap);
    /// a kijelző leforgatás-parancsa (0x10) a mag crank_* műveleteire (zárol)
    ExtAck ext_calib_command(const extdisp_calib_command_t &c);
    /// motoros leforgatás „tartás” a kijelző szívveréséből (a mag zárja alatt hívva)
    void ext_calib_hold(std::uint32_t now_ms);
    bool board_scale_ = true;
    bool ext_hold_req_prev_ = false;       ///< az előző ciklusban kérte a kijelző a tartást
    bool ext_holding_ = false;             ///< a futó motoros leforgatást a kijelző indította / tartja
    float scale_hist_[5] = {};             ///< a mérleg utolsó ~1 s-os értékei (stabilitás)
    int scale_hist_n_ = 0, scale_hist_i_ = 0;
    std::uint32_t scale_hist_ms_ = 0;
    VirtualScreen *vscreen_ = nullptr;     ///< vui_ kimenete
    float vui_timer_ = 0.0f;
    std::unique_ptr<TcLink> tc_;
    std::unique_ptr<isobus::SpeedMessagesInterface> speed_;
    std::unique_ptr<isobus::NMEA2000MessageInterface> nmea_;
    float ui_timer_ = 0.0f;
    bool started_ = false;
    // késleltetett indulás (a terminál lassabban indul, pl. Müller)
    bool start_pending_ = false;
    float start_delay_ = 0.0f;
    std::uint8_t can_channel_ = 0;
    PoolImage pools_[3];
    bool vt_initialized_ = false;          ///< a VT kliens elindult (pool regisztrálva)
    seeder::Lang vt_pool_lang_ = seeder::Lang::Hu;
    float lang_wait_s_ = 0.0f;             ///< mióta várunk a terminál nyelvére
    float lang_req_s_ = 1.0f;              ///< nyelvlekérés (PGN kérés) időzítője
    // újracsatlakozás
    std::atomic<bool> reconnect_req_{false};
    float vt_down_s_ = 0.0f;
    float vt_found_down_s_ = 0.0f;
    float announce_timer_ = 0.0f;
    unsigned announces_ = 0, reconnects_ = 0;
};

} // namespace app
