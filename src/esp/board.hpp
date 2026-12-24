#pragma once
// Hardverprofilok: alapból Waveshare (lent), SEEDER_BOARD_RCV17-tel az ESP32S3 RCv1.7 panel.
// Waveshare ESP32-S3-ETH-8DI-8RO-C (16 MB flash, CAN GPIO17/18, 8 optós bemenet
// GPIO4–11, 8 relé TCA9554-en, W5500 Ethernet). Itt fér el minden: motoros hajtás, HX711 mérleg,
// DS18B20 hőmérők, ADS1115 (külső modul szintillesztővel), AgOpenGPS.
//
// Minden bemenet aktív alacsony: az optocsatoló / érintkező GND-re húz.
#include "seeder/i18n.hpp"

#include <cstddef>
#include <cstdint>

namespace board {

enum class PinKind : std::uint8_t { None, Gpio, Expander };
struct Pin {
    PinKind kind = PinKind::None;
    int num = -1;
    constexpr bool used() const { return kind != PinKind::None; }
};
constexpr Pin NONE{};
constexpr Pin G(int n) { return Pin{PinKind::Gpio, n}; }
constexpr Pin X(int bit) { return Pin{PinKind::Expander, bit}; }

enum class Expander : std::uint8_t { None, PCA9555, TCA9554, PCA9685 };

// ---------------------------------------------------------------------------------------------
// ESP32S3 RCv1.7 (AgOpenGPS Rate Controller panel, Vági F. / Gunics B.) – „kisebb tudású” vetőgép-panel:
// két motor enkóderrel (PWM + DIR a panel motorvezérlőjén), két tartályszenzor, munkakapcsoló,
// kerék- és turbina-jeladó, leforgató gomb, munkalámpák és kuplungok a PCA9685 H-híd kimenetein,
// nyomás az ADS1115-ön, Ethernet (W5500); mérleg (HX711) és hőmérők (DS18B20) a H26 szabad lábain
// (GPIO10–12, 3,3 V!). Nincs: hangjelző.
// Lábkiosztás: Rate_control_ESPRC_01_V1.4 kapcsolási rajz (6. lap) + RC_ESP32 firmware. A két szabályzó
// kimenet a panelen TB67H451 H-híd (IN1 = „Dir”, IN2 = „PWM”, mindkettő PWM): 1. csatorna GPIO4 / 5 → MOT9,
// 2. csatorna GPIO7 / 15 → ZONE1 sorkapocs; a H2 tüskesoron külső Cytronhoz is kijönnek.
// A flow / bin / work bemenetek optocsatolósak (felhúzó feszültség jumperrel).
// FONTOS: a GPIO45 (strapping) a W5500 INT-re kötött → a flash VDD_SPI eFuse-t 3,3 V-ra kell égetni
// az első feltöltés előtt (docs/HARDVER_RCV17_HU.md).
#if defined(SEEDER_BOARD_RCV17)
constexpr const char *HARDWARE_ID = "RCV17";   // az ISOBUS azonosító üzenetben (ASCII)
constexpr const char *NAME = TRN("ESP32S3 RCv1.7 (16 MB, PSRAM nélkül)");
constexpr std::size_t LOG_LINES = 48;                // webes napló: PSRAM nélkül kevesebb sor (≈ 8 kB)
constexpr int CAN_TX_GPIO = 17;
constexpr int CAN_RX_GPIO = 16;                     // MCP2562, 120 Ω lezárás jumperrel
constexpr int I2C_SDA = 8;
constexpr int I2C_SCL = 18;
constexpr Expander EXPANDER = Expander::PCA9685;    // 8 H-híd kimenet: k. kimenet = 2k / 2k+1 csatorna
constexpr std::uint8_t EXPANDER_ADDR = 0x40;
constexpr std::uint8_t ADS1115_ADDR = 0x48;         // a panelen (0–5 V / 4–20 mA)

constexpr Pin WHEEL = G(1);                         // H4 szabad láb: jelillesztés kell (3,3 V!)
constexpr Pin FAN = G(2);                           // H4 szabad láb: jelillesztés kell (3,3 V!)
constexpr Pin METER[2] = {G(21), G(47)};            // FLOW1 / FLOW2 (optós): motorenkóder vagy tengelyjeladó
constexpr Pin WORK = G(40);                         // WORK1 (optós)
constexpr Pin HOPPER[2] = {G(42), G(41)};           // BIN1 / BIN2 (optós) – a rajz szerint BIN1 = GPIO42
constexpr Pin CRANK_BTN = G(9);                     // H26 szabad láb (nem strapping): leforgató gomb, GND-re zár
// kimenetek a PCA9685-ön – a számozás a Waveshare reléivel azonos (k. kimenet = „k. relé”)
constexpr Pin CLUTCH[2] = {X(0), X(1)};             // kimenet 1 / 2
constexpr Pin VALVE = X(2);                         // kimenet 3
constexpr Pin LAMP[2] = {X(3), X(4)};               // kimenet 4 / 5
constexpr Pin COOLER = X(5);                        // kimenet 6: hűtőventilátor
constexpr Pin COOLER_REV = X(6);                    // kimenet 7
constexpr int BUZZER_GPIO = -1;
constexpr bool HAS_ETH = true;
constexpr int ETH_SCLK = 36, ETH_MOSI = 35, ETH_MISO = 37, ETH_CS = 38, ETH_INT = 45, ETH_RST = 48;
// előre = IN2 („PWM”), hátra = IN1 („Dir”). A panel TB67H451-éhez „PWM + PWM” mód kell (IN1 / IN2 felváltva);
// a H2-re kötött külső Cytronhoz „PWM + DIR” (IN1 = DIR, IN2 = PWM).
constexpr int MOTOR_PWM_GPIO[2] = {5, 15};          // 1. csatorna IN2 (MOT9) / 2. csatorna IN2 (ZONE1)
constexpr int MOTOR_AUX_GPIO[2] = {4, 7};           // 1. csatorna IN1 / 2. csatorna IN1
constexpr int DRIVER_EN_GPIO = 13;                  // régebbi paneleken Cytron-engedélyező (újakon nincs bekötve)
constexpr bool DIR_DEFAULT = true;                  // „csak PWM” módban is IN1 = alacsony kimenet (ne lebegjen)
constexpr int HX711_DATA = 11, HX711_CLOCK = 12;   // H26: a HX711 modul VCC/VDD 3,3 V-ról!
constexpr int ONEWIRE_GPIO = 10;                    // H26: 2 db DS18B20, 4,7 kΩ felhúzó a 3,3 V-ra

struct PinInfo {
    const char *pin;
    const char *function;
    const char *note;
};
constexpr PinInfo PINMAP[] = {
    {TRN("CAN TX / RX – GPIO17 / GPIO16"), TRN("ISOBUS (250 kbit/s), Keya motorok, külső kijelző"), TRN("P3 sorkapocs: 1 CAN_L, 2 CAN_H; 120 Ω: H3 jumper (meglévő buszon nyitva)")},
    {TRN("FLOW1 – GPIO21"), TRN("1. adagoló: motorenkóder (vagy tengelyjeladó)"), TRN("optós bemenet")},
    {TRN("FLOW2 – GPIO47"), TRN("2. adagoló: motorenkóder (vagy tengelyjeladó)"), TRN("optós bemenet")},
    {TRN("MOT9 – IN2 GPIO5 / IN1 GPIO4"), TRN("1. adagolómotor (TB67H451)"), TRN("Motorvezérlő = PWM + PWM; H2-n külső vezérlő: Cytron PWM + DIR, IBT-2 PWM + PWM")},
    {TRN("ZONE1 – IN2 GPIO15 / IN1 GPIO7"), TRN("2. adagolómotor (TB67H451)"), TRN("mint fent")},
    {TRN("GPIO13"), TRN("Cytron-engedélyező (régebbi panelek)"), TRN("elektromos hajtásnál magas")},
    {TRN("WORK1 – GPIO40"), TRN("Munkakapcsoló (gép lent)"), TRN("optós; NO vagy NC (beállítás)")},
    {TRN("BIN1 / BIN2 – GPIO42 / GPIO41"), TRN("1. / 2. tartály leürülésgátló"), TRN("optós; NO vagy NC (beállítás)")},
    {TRN("H4: GPIO1"), TRN("Kerékjeladó"), TRN("3,3 V-os láb: optocsatoló / feszültségosztó kell!")},
    {TRN("H4: GPIO2"), TRN("Turbina fordulat"), TRN("3,3 V-os láb: optocsatoló / feszültségosztó kell!")},
    {TRN("H26: GPIO9"), TRN("Leforgató nyomógomb (bekapcsoláskor 3 s: WiFi)"), TRN("GND-re záró gomb")},
    {TRN("H26: GPIO10"), TRN("DS18B20 hőmérők (olajhűtés, 2 db)"), TRN("3,3 V táp, 4,7 kΩ felhúzó a 3,3 V-ra")},
    {TRN("H26: GPIO11 / GPIO12"), TRN("HX711 DATA / CLOCK (leforgatási mérleg)"), TRN("a HX711 VCC/VDD 3,3 V-ról")},
    {TRN("PCA9685 kimenet 1 / 2 (1A–1B / 2A–2B)"), TRN("1. / 2. adagoló kuplung"), TRN("TB67H451: A = +, B = −; csatorna 0 / 2")},
    {TRN("PCA9685 kimenet 3"), TRN("Nyitás / nyomjelző terelőszelep"), TRN("csatorna 4")},
    {TRN("PCA9685 kimenet 4 / 5"), TRN("1. / 2. munkalámpa (állítható)"), TRN("csatorna 6 / 8")},
    {TRN("PCA9685 kimenet 6 / 7"), TRN("Olajhűtő ventilátor / irányváltó (visszafúvás)"), TRN("csatorna 10 / 12")},
    {TRN("PCA9685 kimenet 8"), TRN("Tartalék"), TRN("csatorna 14")},
    {TRN("I2C SDA8 / SCL18"), TRN("PCA9685 (0x40), ADS1115 (0x48), NAU7802 tartálymérleg (0x2A)"), TRN("400 kHz; a NAU7802 modul 3,3 V-ról")},
    {TRN("ADS1115 A0"), TRN("Nyomás (lenyomás)"), TRN("0–5 V")},
    {TRN("W5500: MISO37 MOSI35 SCLK36 CS38 INT45 RST48"), TRN("Ethernet"), TRN("AgOpenGPS, web, Windows-program")},
};
#else
constexpr const char *HARDWARE_ID = "WAVESHARE-8DI8RO";   // az ISOBUS azonosító üzenetben (ASCII)
constexpr const char *NAME = TRN("Waveshare ESP32-S3-ETH-8DI-8RO-C (16 MB)");
constexpr std::size_t LOG_LINES = 120;               // webes napló (≈ 20 kB)
constexpr int CAN_TX_GPIO = 17;
constexpr int CAN_RX_GPIO = 18;
constexpr int I2C_SDA = 42;
constexpr int I2C_SCL = 41;
constexpr Expander EXPANDER = Expander::TCA9554;   // a 8 relé
constexpr std::uint8_t EXPANDER_ADDR = 0x20;
constexpr std::uint8_t ADS1115_ADDR = 0x48;        // külső modul (5 V, I2C szintillesztővel)

constexpr Pin WHEEL = G(4);                         // IN1
constexpr Pin FAN = G(5);                           // IN2
constexpr Pin METER[2] = {G(6), G(7)};              // IN3 / IN4: tengelyjeladó vagy motorenkóder
constexpr Pin WORK = G(8);                          // IN5
constexpr Pin HOPPER[2] = {G(9), G(10)};            // IN6 / IN7
constexpr Pin CRANK_BTN = G(11);                    // IN8: gépre szerelt leforgató nyomógomb
constexpr Pin CLUTCH[2] = {X(0), X(1)};             // relé 1 / 2
constexpr Pin VALVE = X(2);                         // relé 3
constexpr Pin LAMP[2] = {X(3), X(4)};               // relé 4 / 5
constexpr Pin COOLER = X(5);                        // relé 6
constexpr Pin COOLER_REV = X(6);                    // relé 7: hűtőventilátor irányváltó (visszafúvás), 8 tartalék
constexpr int BUZZER_GPIO = 46;                     // a panel hangjelzője (passzív, LEDC 2,7 kHz)
// beépített W5500 Ethernet (SPI) – AgOpenGPS / AgIO hálózat
constexpr bool HAS_ETH = true;
constexpr int ETH_SCLK = 15, ETH_MOSI = 13, ETH_MISO = 14, ETH_CS = 16, ETH_INT = 12, ETH_RST = -1;
constexpr int MOTOR_PWM_GPIO[2] = {47, 48};         // motorvezérlő PWM (előre / IBT-2 RPWM)
// második motorvezérlő-jel: PWM + DIR módban a DIR, IBT-2 módban az LPWM (hátra). Csak irányváltós
// bekötésnél kapcsoljuk be (a GPIO45 indításkori „strapping” láb: indításkor nem húzhatja fel semmi).
constexpr int MOTOR_AUX_GPIO[2] = {21, 45};
constexpr int DRIVER_EN_GPIO = -1;                 // motorvezérlő engedélyező (itt nincs)
constexpr bool DIR_DEFAULT = false;                 // alap motorvezérlő: a beállítás szerint
constexpr int HX711_DATA = 1, HX711_CLOCK = 2;
constexpr int ONEWIRE_GPIO = 3;                     // 2 db DS18B20, 4,7 kΩ felhúzó a 3,3 V-ra

// Lábkiosztás a webes felülethez és a dokumentációhoz (Rendszer → Lábkiosztás)
struct PinInfo {
    const char *pin;        ///< csatlakozó / GPIO
    const char *function;   ///< funkció
    const char *note;       ///< bekötés, megjegyzés
};
constexpr PinInfo PINMAP[] = {
    {TRN("CAN TX / RX – GPIO17 / GPIO18"), TRN("ISOBUS (250 kbit/s)"), TRN("beépített adó-vevő (-C változat)")},
    {TRN("IN1 – GPIO4"), TRN("Kerékjeladó"), TRN("optós bemenet, 5–36 V jel / zárás")},
    {TRN("IN2 – GPIO5"), TRN("Turbina fordulat"), TRN("optós bemenet")},
    {TRN("IN3 – GPIO6"), TRN("1. adagoló: tengelyjeladó vagy motorenkóder"), TRN("optós bemenet")},
    {TRN("IN4 – GPIO7"), TRN("2. adagoló: tengelyjeladó vagy motorenkóder"), TRN("optós bemenet")},
    {TRN("IN5 – GPIO8"), TRN("Munkakapcsoló (gép lent)"), TRN("NO vagy NC (beállítás)")},
    {TRN("IN6 – GPIO9"), TRN("1. tartály leürülésgátló"), TRN("NO vagy NC (beállítás)")},
    {TRN("IN7 – GPIO10"), TRN("2. tartály leürülésgátló"), TRN("NO vagy NC (beállítás)")},
    {TRN("IN8 – GPIO11"), TRN("Leforgató nyomógomb a gépen"), TRN("NO gomb (beállítás: Kapcsolók)")},
    {TRN("Relé 1"), TRN("1. adagoló kuplung"), TRN("TCA9554 P0")},
    {TRN("Relé 2"), TRN("2. adagoló kuplung"), TRN("TCA9554 P1")},
    {TRN("Relé 3"), TRN("Nyitás / nyomjelző terelőszelep"), TRN("TCA9554 P2")},
    {TRN("Relé 4"), TRN("1. munkalámpa"), TRN("TCA9554 P3")},
    {TRN("Relé 5"), TRN("2. munkalámpa"), TRN("TCA9554 P4")},
    {TRN("Relé 6"), TRN("Hűtőventilátor"), TRN("TCA9554 P5")},
    {TRN("Relé 7"), TRN("Hűtőventilátor irányváltó (visszafúvás)"), TRN("TCA9554 P6 – motor polaritásváltó / hidraulika")},
    {TRN("Relé 8"), TRN("Tartalék"), TRN("TCA9554 P7")},
    {TRN("GPIO47"), TRN("1. adagolómotor PWM (IBT-2: RPWM)"), TRN("Cytron / Pololu: PWM · IBT-2: RPWM, R_EN+L_EN 5 V-ra")},
    {TRN("GPIO48"), TRN("2. adagolómotor PWM (IBT-2: RPWM)"), TRN("mint fent, 2. motor")},
    {TRN("GPIO21"), TRN("1. motor DIR (PWM+DIR) / LPWM (IBT-2)"), TRN("csak irányváltós bekötésnél")},
    {TRN("GPIO45"), TRN("2. motor DIR (PWM+DIR) / LPWM (IBT-2)"), TRN("indításkor nem húzhatja fel semmi (strapping láb)")},
    {TRN("GPIO1 / GPIO2"), TRN("HX711 DATA / CLOCK (leforgatási mérleg)"), TRN("3,3 V táp")},
    {TRN("GPIO3"), TRN("DS18B20 hőmérők (1-Wire)"), TRN("4,7 kΩ felhúzó a 3,3 V-ra")},
    {TRN("I2C SDA42 / SCL41"), TRN("TCA9554 relék (0x20), ADS1115 (0x48), NAU7802 tartálymérleg (0x2A)"), TRN("ADS1115: külső modul szintillesztővel; NAU7802 3,3 V-ról")},
    {TRN("ADS1115 A0 / A1–A2 / A3"), TRN("Nyomás / motoráram / tartalék"), TRN("0–5 V")},
    {TRN("GPIO12–16 (belső)"), TRN("W5500 Ethernet (INT, MOSI, MISO, SCLK, CS)"), TRN("AgOpenGPS / AgIO hálózat")},
    {TRN("GPIO46"), TRN("Hangjelző (a panelen)"), TRN("leforgatás: fordulatonként rövid, célnál hosszú")},
};

#endif

// Pergésszűrés: ennél rövidebb impulzusközt eldobunk
constexpr std::uint32_t WHEEL_MIN_PERIOD_US = 1000;   // max. 1 kHz
constexpr std::uint32_t FAN_MIN_PERIOD_US = 300;      // max. ~3 kHz
constexpr std::uint32_t METER_MIN_PERIOD_US = 400;    // enkóder max. 2,5 kHz
constexpr std::uint32_t SAMPLE_MS = 5;                // I/O bővítő mintavétel (reed: 3 minta = 15 ms)

} // namespace board
