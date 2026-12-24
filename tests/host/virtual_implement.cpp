// Virtuális munkagép: a vetőgép vezérlője PC-s programként, valódi terminálhoz, hardver nélkül.
// Ugyanaz a mag és ISOBUS réteg fut, mint az ESP32-n; a turbina, az adagolók és a munkakapcsoló szimulált.
// A buszt TCP-n éri el (Proemion CANlink protokoll): egy hubon át más programokkal (pl. AgIsoVirtualTerminal),
// vagy egy valódi CANlinken át egy valódi terminállal.
//
// Használat: virtual_seeder [--interface 127.0.0.1:30004] [--speed km/h]
//   --speed nélkül a sebesség az ISOBUS-ról jön (traktor vagy virtuális traktor)
#include "seeder_app.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/proemion_canlink_interface.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_stack_logger.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

extern const unsigned char POOL_HU[];
extern const unsigned int POOL_HU_SIZE;
extern const unsigned char POOL_EN[];
extern const unsigned int POOL_EN_SIZE;

namespace {
std::atomic<bool> running{true};

class WarningLogger : public isobus::CANStackLogger {
public:
    void sink_CAN_stack_log(LoggingLevel level, const std::string &text) override {
        if (level >= LoggingLevel::Warning) std::printf("[stack] %s\n", text.c_str());
    }
};

// Windowson a konzolba kattintás szövegkijelölést indít, és a következő kiíráskor megáll a program;
// a buszon ez eltűnt munkagépnek látszana.
void prepare_console() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(input, &mode))
        SetConsoleMode(input, (mode & ~static_cast<DWORD>(ENABLE_QUICK_EDIT_MODE)) | ENABLE_EXTENDED_FLAGS);
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);
}
} // namespace

int main(int argc, char **argv) {
    std::string address = "127.0.0.1:30004";
    float speed_kmh = -1.0f;
    for (int i = 1; i < argc; i += 2) {
        const std::string option = argv[i];
        if (i + 1 < argc && option == "--interface") address = argv[i + 1];
        else if (i + 1 < argc && option == "--speed") speed_kmh = static_cast<float>(std::atof(argv[i + 1]));
        else {
            std::printf("virtual_seeder [--interface 127.0.0.1:30004] [--speed km/h]\n");
            return 2;
        }
    }
    prepare_console();
    std::signal(SIGINT, [](int) { running = false; });

    static WarningLogger logger;
    isobus::CANStackLogger::set_can_stack_logger_sink(&logger);
    isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Warning);

    auto driver = std::make_shared<isobus::ProemionCANLinkInterface>(address);
    isobus::CANHardwareInterface::set_number_of_can_channels(1);
    isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, driver);
    if (!isobus::CANHardwareInterface::start() || !driver->get_is_valid()) {
        std::printf("Nincs kapcsolat / no connection: %s\n", address.c_str());
        return 1;
    }

    app::Shared shared;
    {
        seeder::Settings s = seeder::default_settings();
        s.speed_src = speed_kmh < 0.0f ? 1 : 3;     // ISOBUS vagy szimulált
        if (speed_kmh >= 0.0f) s.sim_speed = speed_kmh;
        s.sim_inputs = 1;                           // turbina, adagolók, munkakapcsoló
        s.tc_geo = 1;
        seeder::normalize(s);
        shared.core.load(s, seeder::Persistent{});
    }
    app::SeederApp seeder_app(shared);
    if (!seeder_app.start(0, {POOL_HU, POOL_HU_SIZE}, {POOL_EN, POOL_EN_SIZE})) {
        std::printf("A vetőgép nem indult el / the seeder did not start\n");
        return 1;
    }
    std::printf("Virtuális vetőgép / virtual seeder: %s\n"
                "A beállításokat nem menti / settings are not saved. Ctrl+C: kilépés / exit\n",
                address.c_str());

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    auto reported = last;
    bool claimed = false, connected = false;
    while (running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const auto now = Clock::now();
        seeder_app.update(std::chrono::duration<float>(now - last).count(), app::HwInputs{});
        last = now;
        const auto diag = seeder_app.diag();
        if (diag.address_claimed && !claimed) std::printf("Cím / address: 0x%02X\n", static_cast<unsigned>(diag.address));
        claimed = diag.address_claimed;
        if (diag.vt_connected != connected) {
            connected = diag.vt_connected;
            std::printf(connected ? "Terminál csatlakozva / connected to the terminal\n"
                                  : "Nincs terminál / lost the terminal\n");
        }
        std::lock_guard<std::mutex> guard(shared.lock);
        shared.core.settings_dirty = shared.core.persistent_dirty = false;
        if (now - reported >= std::chrono::seconds(5)) {
            reported = now;
            const auto &st = shared.core.status();
            std::printf("%.1f km/h, vetés / sowing: %s\n", static_cast<double>(st.speed_kmh), st.master ? "BE / on" : "KI / off");
        }
    }
    isobus::CANHardwareInterface::stop();
    std::_Exit(0); // a stack szálait nem várjuk meg
}
