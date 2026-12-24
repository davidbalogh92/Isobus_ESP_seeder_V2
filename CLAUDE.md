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

## AgIsoImplementBase (az ISOBUS-réteg alapja)

Az ISOBUS közös része (cím, VT- és TC-kapcsolat, diagnosztika, STOP gomb, sebességüzenetek, AUX-N,
szakaszdöntés, indítási engedély) az [AgIsoImplementBase](https://github.com/gunicsba/AgIsoImplementBase)
könyvtárban van. A vetőgép ehhez a `src/app/seeder_implement.*`-ban kapcsolódik.

* Kimenet csak akkor mozoghat, ha az alap engedi (`Inputs::operating` vagy `service`); indítani csak a kezelő
  indíthat, újracsatlakozás, TC-érték vagy időzítő nem.
* Az alap és az AgIsoStack commitja **két helyen** van rögzítve: `platformio.ini` és `host/CMakeLists.txt`.
  Az AgIsoStack verziója az legyen, amit az alap `CMakeLists.txt`-je használ. Verzióváltáskor az alap
  `CHANGES.md`-jét kell végigkövetni.
* A buszt 2 ms-onként szolgáljuk ki (`SeederApp::poll`), a szabályzás 20 ms-os (`SeederApp::update`). A VT
  egyszerre egy parancsra válaszol, ritkább kiszolgálással a képernyő láthatóan késik.
* A korábbi `LockFreeQueue`-javítás megszűnt: a rögzített AgIsoStack `MPSCQueue`-t használ, ami több író
  szálra készült.

## Angol nyelv (i18n)

* A forrásban minden szöveg magyar. Kezelőnek szóló szöveg **csak jelölve** kerülhet be: C++-ban `tr("…")`
  (adatban, pl. táblázatban `TRN("…")`, megjelenítéskor `tr()`), a weben `T('…')` / `TN('…')` (helyőrző:
  `{0}`), a Windows-programban `L.T("…")` / `L.N("…")`. A VT pool szövegei a generátorban automatikusan fordulnak.
* Az angol szöveg a `tools/i18n/en_*.py` szótárakba kerül (VT, paraméterek, firmware, web, Windows), utána
  `python tools/gen_i18n.py` és `python tools/pool/generate_pool.py --preview`. Hiányzó fordítás, eltérő
  printf / `{0}` helyőrző vagy a VT-n el nem férő angol felirat → a generátor hibával leáll (rövidebb VT-alak:
  `EN_VT_ONLY`). A `tests/python/test_i18n.py` a tr() nélkül maradt magyar szövegeket is kiszűri.
* A napló (`web::log`) szándékosan magyar marad.
* A VT pool két nyelven készül, azonos objektumazonosítókkal (`object_pool.iop`, `object_pool_en.iop`); a
  méretezési tábla nyelvenként külön (`vt::POOL_TABLES`). A nyelvet az AgIsoImplementBase választja.

## Ellenőrzés

* `python tools/gen_params.py` → `tools/pool/generate_pool.py --preview` → `tools/gen_i18n.py` (paraméter / VT /
  szöveg változásnál)
* `build-host`: `cmake ../host && make -j8 && ctest` (test_core, test_app, iop_check, isobus_sim)
* `python -m unittest discover -s tests/python`
* VT-pool változásnál a Windows-program mintái: `build-host/web_demo 8099` + `tools/capture_vt_fixtures.py`
* Push után a CI-nek mindkét panelre zöldnek kell lennie.
