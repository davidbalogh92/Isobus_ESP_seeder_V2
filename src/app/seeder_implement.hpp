#pragma once
// A vetőgép mint agiso::Implement (AgIsoImplementBase): ez a réteg köti a vezérlőmagot (seeder::Seeder) a közös
// ISOBUS-alaphoz. A buszt az alap futtatja (cím, VT, TC, AUX-N, diagnosztika, STOP gomb, sebességüzenetek), és ő mondja
// meg, szabad-e mozgatni valamit. Itt csak az van, ami ettől a géptől vetőgép:
//   * ki ez a gép (NAME, azonosító adatok), mit tud, mekkora (a beállításokból);
//   * mit állítson le vészhelyzetben (enter_safe_state);
//   * az adagolók értékei a Task Controllernek (extend_ddop, tc_read, tc_write);
//   * az engedély átadása a magnak (before_core).
// Az alap minden függvényt az update() szálából hív; a magot a web és a kijelző miatt a Shared zárja védi.
#include "aux_n.hpp"
#include "pool_scaler.hpp"
#include "seeder_app.hpp"

#include "agiso_implement/implement.hpp"
#include "agiso_implement/implement_runtime.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace app {

/// A gép geometriája a TC-nek (ISO 11783-10: X előre +, Y jobbra +, mm, a DRP-hez képest).
/// Függesztett: DRP = vonópont, a csoroszlyák B-vel mögötte. Vontatott: DRP = a kerékagy, a
/// vonópont C-vel előtte, a csoroszlyák B-vel a csuklópont mögött. Kormányzott vonórúd:
/// vonópont A + C, csuklópont C előtt.
agiso::Geometry make_geometry(const seeder::Settings &s);

/// DDI 157 csatlakozótípus a beállítás szerinti csatlakozásból.
agiso::Connector connector_type_for(int hitch);

class SeederImplement final : public agiso::Implement {
public:
    /// Az alkalmazásréteg teendői (a mag zárja nélkül hívva)
    struct Hooks {
        std::function<void(agiso::ImplementRuntime &)> started;   ///< az alap elindult: VT felület, külső kijelző
        std::function<void(const agiso::Inputs &)> cycle;         ///< egy vezérlési ciklus
        std::function<void(const agiso::VtEvent &)> vt_event;     ///< a kezelő a terminálon
    };

    SeederImplement(Shared &shared, AuxN &aux, Hooks hooks);

    /// a beágyazott object poolok (magyar, angol); a start() előtt
    void set_pools(PoolImage hu, PoolImage en);
    /// a panel egyedi sorszáma (ESP32: MAC-cím) és neve; enélkül minden példány NAME-je azonos volna
    void set_unit(std::uint32_t identity_number, const std::string &serial, const std::string &hardware);

    /// Azok a beállítások, amelyeket az alap csak induláskor olvas (hajtás, TC, TC-GEO): változáskor újraindítandó.
    std::uint32_t capability_key() const;
    /// A DDOP-ot meghatározó beállítások: változáskor ImplementRuntime::geometry_changed().
    std::uint32_t geometry_key() const;

    // --- a vezérlési ciklus két vége, a mag zárja ALATT hívandó
    /// az alap engedélye, a sebességek és a szakaszok a magnak
    void before_core(const agiso::Inputs &in, seeder::TickInputs &core_in);
    /// a TC értesítése a megváltozott értékekről
    void after_core(const agiso::Inputs &in);

    // --- agiso::Implement
    agiso::Identity identity() const override;
    agiso::Capabilities capabilities() const override;
    void enter_safe_state(agiso::SafeReason reason) override;
    void tick(const agiso::Inputs &in) override { hooks_.cycle(in); }
    void on_start(agiso::ImplementRuntime &runtime) override;
    std::optional<agiso::Speed> choose_speed(const agiso::SpeedSources &speeds) override;
    std::vector<std::string> languages() const override { return {"en", "hu"}; }   // ismeretlen nyelvnél az első
    std::string translate(const std::string &text, const std::string &language) const override;
    agiso::Geometry geometry() const override;
    bool read_work_switch() override;
    agiso::ObjectPool object_pool(const std::string &language) const override;
    bool read_object_pool(const isobus::VirtualTerminalClient &vt, const std::string &language, std::uint32_t offset,
                          std::uint32_t count, std::uint8_t *buffer) const override;
    void on_vt_event(const agiso::VtEvent &event) override { hooks_.vt_event(event); }
    void on_aux_event(const agiso::AuxEvent &event) override;
    std::vector<agiso::AuxDevice> load_aux_assignments() override;
    void save_aux_assignments(const std::vector<agiso::AuxDevice> &devices) override;
    bool extend_ddop(isobus::DeviceDescriptorObjectPool &pool, const std::string &language) const override;
    bool tc_read(std::uint16_t element, std::uint16_t ddi, std::int32_t &value) override;
    bool tc_write(std::uint16_t element, std::uint16_t ddi, std::int32_t value) override;

private:
    seeder::Settings settings() const;
    void sync_operation(const agiso::Inputs &in, seeder::TickInputs &core_in);
    void sync_service(const agiso::Inputs &in, float dt_s);
    void sync_sections(const agiso::Inputs &in, const seeder::TickInputs &core_in);
    void close_lost_sections(const bool (&wanted)[seeder::MAX_SECTIONS]);
    void restore_lost_sections();

    Shared &shared_;
    AuxN &aux_;
    Hooks hooks_;
    agiso::ImplementRuntime *runtime_ = nullptr;
    PoolImage pools_[2];                    ///< magyar, angol
    mutable ScaleTarget scale_;             ///< a terminál méretei az éppen futó feltöltéshez
    std::uint32_t identity_number_;
    std::string serial_ = "0";
    std::string hardware_ = "PC";

    bool vt_seen_ = false;                  ///< az indulás óta volt már terminál
    bool standalone_ = true;                ///< terminál nélkül, a webről / Windows-programról vezérelve
    bool stopped_ = false;                  ///< talajhajtás terminál nélkül: a STOP gomb óta nem emelték ki
    bool last_master_ = false, last_service_ = false, last_auto_ = false, last_down_ = false;
    bool lift_told_ = false;                ///< az „emeld ki, engedd le” üzenet kiment
    bool service_blocked_ = false;          ///< leállt: a gombot előbb el kell engedni
    float idle_s_ = 0.0f;                   ///< ennyi ideje nem kér szervizmozgást senki
    float sim_lift_s_ = 0.0f;
    bool sim_stopped_ = false;
    bool aog_was_auto_ = false;
    bool aog_wanted_[seeder::MAX_SECTIONS] = {false, false};
    bool tc_was_auto_ = false;
    bool closed_by_loss_[seeder::MAX_METERS] = {false, false};   ///< a szakaszforrás kiesésekor zárva maradt
    bool tc_was_connected_ = false;
    std::int32_t last_rate_[seeder::MAX_METERS] = {-1, -1};
    std::map<std::uint16_t, bool> aux_active_;                   ///< AUX funkció: a kezelő lenyomta
};

/// A jelenleg Ready AUX eszközök aktív hozzárendelései a joystick címkékhez (aux_label_protocol.h).
std::vector<AuxDevice> active_aux_assignments(isobus::VirtualTerminalClient &vt);

} // namespace app
