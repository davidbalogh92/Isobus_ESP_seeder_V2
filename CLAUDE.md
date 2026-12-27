# Vetőgép V2 – fejlesztési szabályok

* A kommunikáció magyarul megy (kód-megjegyzések, dokumentáció, commit üzenetek is).
* Hardvert nem égetünk / nem flashelünk: a felhasználó tölti fel (USB vagy OTA) és teszteli.
* A VT-felület maradjon VT2- és VT3-kompatibilis.

## Két panel, párhuzamosan

Minden fejlesztés **mindkét panelre** készül, és mindkettőre fordul (CI: `waveshare_8di8ro`, `rcv17_16mb`):

| | Waveshare ESP32-S3-ETH-8DI-8RO-C | ESP32S3 RCv1.7 (Rate Controller) |
|---|---|---|
| Fordítási környezet | `waveshare_8di8ro` | `rcv17_16mb` (`SEEDER_BOARD_RCV17`, PSRAM nélkül) |
| Kiadás | `VETOGEP_WAVESHARE_16MB_…` | `VETOGEP_RCV17_16MB_…` |
| Leírás | README.md | docs/HARDVER_RCV17_HU.md |

A panelfüggő rész csak a `src/esp/board.hpp` (lábak, képességek) és az `src/esp/io.cpp` (meghajtók);
a mag (`src/core`, `include/seeder`) és az alkalmazásréteg (`src/app`) közös.

**Ha egy új funkció a két panelen nem egyformán valósítható meg, megvalósítás előtt meg kell beszélni
a felhasználóval** (nem találgatunk, nem döntünk helyette). Ismert eltérések, amelyekre figyelni kell:

* RCv1.7-en nincs: hangjelző, szabad relé helyett H-híd kimenet. HX711 mérleg (GPIO11/12) és DS18B20
  (GPIO10) a H26 nyers 3,3 V-os lábain van.
* RCv1.7-en minden szabad láb foglalt (GPIO1 kerék, 2 turbina, 9 leforgató gomb, 10 hőmérő, 11/12 mérleg;
  a 3 és 46 strapping) – új bemenethez / kimenethez előbb meg kell beszélni, mi kerüljön ki vagy hová.
* Motorvezérlő: Waveshare – külső vezérlő (PWM / PWM+DIR / PWM+PWM); RCv1.7 – saját TB67H451 (PWM+PWM)
  vagy külső Cytron a H2-n (PWM+DIR).
* CAN-lábak: Waveshare 17/18, RCv1.7 17/16. Kimenetek: Waveshare TCA9554 relék, RCv1.7 PCA9685 H-hidak.
* Új bemenet / kimenet felvételekor mindkét panelen ki kell jelölni a helyét (vagy megbeszélni, hogy az
  egyiken nincs), és frissíteni mindkét PINMAP-et és leírást.

## AgIsoStack++ javítás (LockFreeQueue, több író szál)

A CAN küldősor (`LockFreeQueue`, `utility/include/isobus/utility/thread_synchronization.hpp`) eredetileg
csak egy író szálra biztonságos, nálunk viszont több szál küld (CAN frissítő szál: ETP; VT kliens szála:
Working Set Maintenance; minden `send_can_message` hívó) → időnként elveszett egy ETP-keret, a VT bontotta
a pool feltöltését. Javítás: `std::mutex` a `push` köré (a peek / pop egy olvasó, zár nélkül marad).

* PlatformIO: `extra_scripts = pre:tools/pio_patch_agisostack.py` (logika: `tools/agisostack_patch.py`),
  a `.pio/libdeps/<env>/…` fejlécen; PC-s build: ugyanaz a csere a `host/CMakeLists.txt`-ben.
* Idempotens; nem illő mintánál (más AgIsoStack verzió) a fordítás hibával leáll.
* **AgIsoStack verzióváltáskor felül kell vizsgálni** (van-e már ilyen javítás a könyvtárban, illik-e a
  minta) – a `test_queue` (ctest: lockfree_queue_multi_writer) javítás nélkül elbukik.
* A szálkezelést (VT kliens `initialize(true)`) nem alakítjuk át: a zár az általános javítás.

## Fordítások (i18n: angol, orosz)

* A forrásban minden szöveg magyar. Kezelőnek szóló szöveg **csak jelölve** kerülhet be: C++-ban `tr("…")`
  (adatban, pl. táblázatban `TRN("…")`, megjelenítéskor `tr()`), a weben `T('…')` / `TN('…')` (helyőrző:
  `{0}`), a Windows-programban `L.T("…")` / `L.N("…")`. A VT pool szövegei a generátorban automatikusan fordulnak.
* A fordítások a `tools/i18n/{en,ru}_*.py` szótárakba kerülnek (VT, paraméterek, firmware, web, Windows), utána
  `python tools/gen_i18n.py` és `python tools/pool/generate_pool.py --preview`. Hiányzó fordítás, eltérő
  printf / `{0}` helyőrző vagy a VT-n el nem férő felirat → a generátor hibával leáll (rövidebb VT-alak:
  `EN_VT_ONLY` / `RU_VT_ONLY`). A `tests/python/test_i18n.py` a tr() nélkül maradt magyar szövegeket is kiszűri.
* A napló (`web::log`) szándékosan magyar marad.
* A VT pool három nyelven készül, azonos objektumazonosítókkal (`object_pool.iop`, `object_pool_en.iop`,
  `object_pool_ru.iop`); az orosz pool ISO 8859-5 kódolású, FontType 5 (a futásidejű szövegeket a `vt_cyrillic`
  kódolja). A méretezési tábla nyelvenként külön (`vt::POOL_TABLES`). A nyelvet a `SeederApp::vt_language_step`
  választja (`ui_lang`: 0 automatikus, 1 magyar, 2 angol, 3 orosz; a terminál Language Commandja szerint).

## Ellenőrzés

* `python tools/gen_params.py` → `tools/pool/generate_pool.py --preview` → `tools/gen_i18n.py` (paraméter / VT /
  szöveg változásnál)
* `build-host`: `cmake ../host && make -j8 && ctest` (test_core, test_app, test_queue, iop_check, isobus_sim)
* `python -m unittest discover -s tests/python`
* VT-pool változásnál a Windows-program mintái: `build-host/web_demo 8099` + `tools/capture_vt_fixtures.py`
* Push után a CI-nek mindkét panelre zöldnek kell lennie.
