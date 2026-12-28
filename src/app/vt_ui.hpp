#pragma once
// VT kezelőfelület: az object pool objektumainak frissítése és a kezelői események feldolgozása.
#include "seeder_app.hpp"
#include "vt_sink.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace app {

/// UTF-8 → a VT Latin-1 fontja (ő→õ, ű→û, ismeretlen → '?'), legfeljebb max_chars karakter.
std::string vt_latin1(const char *utf8, std::size_t max_chars);
/// UTF-8 → a VT ISO 8859-5 (cirill) fontja (orosz pool), legfeljebb max_chars karakter.
std::string vt_cyrillic(const char *utf8, std::size_t max_chars);
/// A futásidőben küldött szöveg a terminál betűkészletére kódolva az aktuális nyelv szerint (magyar/angol:
/// Latin-1, orosz: ISO 8859-5).
std::string vt_text(const char *utf8, std::size_t max_chars);

/// Geometria oldal vázlata (PIC_GEO index) a csatlakozás és a távolságok szerint.
int geo_picture(int hitch, float b_m, float c_m);

/// A valódi ISOBUS terminál mint kimenet.
std::unique_ptr<VtSink> make_real_vt_sink(std::shared_ptr<isobus::VirtualTerminalClient> client);

/// A kezelőfelület logikája (oldalak, softkey-ek, értékek). Ugyanez fut a terminálra és – külön
/// példányban, saját oldalállapottal – a virtuális képernyőre (Windows-program).
class VtUi {
public:
    VtUi(Shared &shared, std::unique_ptr<VtSink> sink);

    /// Kijelzés frissítése a pillanatkép alapján (kb. 200 ms-onként hívandó).
    void update(const Snapshot &snap);

    unsigned sent() const { return sent_; }
    unsigned failed() const { return failed_; }
    const char *page_name() const;
    VtSink &sink() { return *sink_; }
    /// a menü WiFi gombja (a WiFi szerviz mód az alkalmazásrétegben él)
    void set_wifi_toggle(std::function<void()> f) { wifi_toggle_ = std::move(f); }

    // kezelői események (VT eseményszál vagy web); activation: 0 elengedve, 1 lenyomva, 2 nyomva tartva,
    // 3 megszakítva (ISO 11783-6)
    void on_softkey(std::uint16_t object, std::uint8_t activation);
    void on_button(std::uint16_t object, std::uint8_t activation);
    void on_numeric(std::uint16_t object, std::uint32_t value);

    /// a VT esemény-diszpécsereire feliratkozik (valódi terminálnál)
    void attach(isobus::VirtualTerminalClient &client);

private:
    std::function<void()> wifi_toggle_;
    enum class Page : std::uint8_t { Main, Func, Info, Menu, Settings, Calib, Diagnose, Tune, Jam, Group, TuneInfo, Tank };

    void go(Page page, std::uint16_t mask = 0);
    void open_group(int g);
    void back_from_settings();

    // gyorsítótárazott küldés: csak változáskor, sikertelen küldésnél a következő ciklus újrapróbálja
    bool budget_ok() const { return budget_ > 0; }
    void num(std::uint16_t id, std::int64_t value);
    void shown(std::uint16_t id, bool show);
    void fill(std::uint16_t fill_id, std::uint8_t colour);
    void text(std::uint16_t id, const std::string &value);
    void active_mask(std::uint16_t mask);
    void softkeys(std::uint16_t mask, std::uint16_t sk);
    bool cached(std::uint64_t key, std::uint32_t value) const;
    void remember(std::uint64_t key, std::uint32_t value);

    void update_main(const Snapshot &s);
    void update_info(const Snapshot &s);
    void update_inputs(const Snapshot &s);
    void update_pages(const Snapshot &s);
    void update_calib(const Snapshot &s);
    void update_diagnose(const Snapshot &s);
    void update_tank(const Snapshot &s);
    void update_tune(const Snapshot &s);
    void update_jam(const Snapshot &s);

    Shared &shared_;
    std::unique_ptr<VtSink> sink_;
    std::recursive_mutex mx_;   ///< update() és az eseménykezelők között (cache_, időzítők)
    std::unordered_map<std::uint64_t, std::uint32_t> cache_;
    bool was_connected_ = false;
    int budget_ = 0;
    unsigned sent_ = 0, failed_ = 0;
    std::uint32_t last_msg_seq_ = 0;
    float msg_timer_ = 0.0f;       ///< visszajelzés megjelenítési ideje (s)

    // A VT eseményszál csak ezeket állítja; minden VT parancsot az update() küld.
    std::atomic<std::uint8_t> page_{static_cast<std::uint8_t>(Page::Main)};
    std::atomic<std::uint16_t> page_mask_{0};
    std::atomic<bool> settings_from_calib_{false};
    std::atomic<int> tune_meter_{0};
    std::atomic<int> jam_meter_{0};
    std::atomic<int> group_{-1};
    std::atomic<std::uint16_t> return_mask_{0};   ///< önhangolás / próba után ide tér vissza          ///< az aktuális beállítás-csoport       ///< visszafordítás próbára kiválasztott adagoló    ///< önhangolásra kiválasztott adagoló
    std::atomic<std::uint8_t> page_before_alarm_{static_cast<std::uint8_t>(Page::Main)};
    std::atomic<std::uint16_t> mask_before_alarm_{0};
    std::atomic<bool> alarm_shown_{false};
    std::atomic<std::uint32_t> alarm_dismissed_{0}; ///< a nyugtázáskor aktív riasztások
};

} // namespace app
