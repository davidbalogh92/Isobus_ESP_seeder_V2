# Vetőgép ISOBUS vezérlő / Seeder ISOBUS controller – ESP32-S3 (v2)

**[English](#english) · [Magyar](#magyar)**

![Main screen / Főképernyő](docs/vt_preview/01_fokepernyo.png)

---

## English

A home-made ISOBUS implement controller (ECU) for **Accord-type volumetric (variable-volume meter) seed drills**,
with ground drive and electromagnetic clutches or electric meter motors. It shows its own user interface on a Müller
(or any other ISO 11783 VT3+) terminal, works with a Task Controller (TC-BAS / TC-SEC / TC-GEO), connects to
**AgOpenGPS** over Ethernet, and has a web interface, a **Windows program** (SeederVT) and over-the-air (OTA) updates.

**Boards:** **Waveshare ESP32-S3-ETH-8DI-8RO-C** (all functions) and **ESP32S3 RCv1.7** (AgOpenGPS Rate Controller
board, a second board with fewer free pins) – see the pinout tables in the Hungarian section and
[docs/HARDVER_RCV17_HU.md](docs/HARDVER_RCV17_HU.md).

> ⚠️ **Work in progress.** The firmware runs on the test bench with a real terminal, joystick and meter drive. **The seeder controller
> has not been tested in the field yet – so far only on the bench.** The
> **enclosure, the power supply, the fuses and the implement / tractor wiring are still being designed** – the
> current setup is a test bench, not yet a permanent installation on a machine.
>
> 📖 **A user manual is coming soon.**

#### Please read before you build one

This is a hobby project, shared in the hope that it is useful to others. It is **not a certified ISOBUS (AEF)
product**, and the fact that it works with my machines is no guarantee that it will work with yours.

The controller and the firmware alone are not enough for success. Most of my own problems were not in the software
but in the wiring: CAN-H and CAN-L were not on the same pins on the joystick and on the ECU harness, and the bus
termination (120 Ω resistors) was wrong. Before connecting to a real machine, please make sure you know the pinout
of your harness and **measure the bus** (with power off, about 60 Ω between CAN-H and CAN-L).

Building, connecting and using it – especially on factory ECUs and machines – is **at your own risk**. I cannot take
responsibility for damage to anyone else's machine, ECU or equipment, or for any consequences of its use. When in
doubt, test it on a bench first, not on the machine in the field.

The licence below covers the software. The **hardware side – choosing the parts, the power supply, fuses, cables,
connectors, the electrical installation in the vehicle / on the machine, and for this controller the driven outputs
(meter motors, clutches, relays, valves) – is done by whoever builds it**, and is their own responsibility. Faulty
wiring or a missing fuse can damage electronics or even cause a fire. If you are not sure about vehicle electrics,
have the installation done or checked by a qualified person. I accept no liability for damage, fire or injury
resulting from building, wiring or installing it, or from moving the machine with it.

### Features

| Area | Function |
|---|---|
| Machine | working width (default 6 m), 1–2 meters, 1–2 tanks (compartments), 1–2 sections; with two meters: left / right half width or front / rear row |
| Drive | **ground drive + electromagnetic clutch** per meter, or **electric motor** with encoder: PWM motor driver (PWM only / PWM + DIR – Cytron, Pololu / PWM + PWM – IBT-2, BTS7960) or **Keya CAN motor** (on the shared ISOBUS CAN); one motor per meter or one motor for both meters (clutches switch); PI + feed-forward regulation, ramps |
| Blockage | with electric drive the controller checks that the motor turns; optional **reverse-and-retry**, then stop and alarm; bench test page; load indicator learned per crop |
| Metering | target rate per meter (kg/ha), ±% steps; with electric drive the kg/ha is turned into motor speed from the calibrated kg/revolution; calibration data can be copied to the other meter with one key |
| Motor self-tuning | on a standing machine: measures start / stop PWM, speed at 25 / 50 / 75 / 100% PWM and response time, and proposes the settings |
| Manual mode, pre-fill | AUTO ↔ MANUAL (+/− steps the motor speed); tube pre-fill at the start ("START – you can go") so no gap is left at the headland |
| Section control | 2 independent meter keys + automatic section control; **source: none / ISOBUS Task Controller (TC-SEC) / AgOpenGPS** |
| AgOpenGPS | machine module in AgIO (5.7.2, 6.3.3, 6.7) over Ethernet: speed (PGN 254), sections (PGN 239), painting / work switch (PGN 234: green = automatic, yellow = manual); fixed IP (default 192.168.5.130) or DHCP |
| Speed | wheel sensor (pulses/100 m, 100 m calibration), ISOBUS (ground / radar / GPS, tractor wheel, machine-selected, NMEA), AgOpenGPS, with wheel fallback; simulated; **wheel – GPS difference (slip)** display and alarm |
| Work switch, clutches | none / NO / NC; "down" is a condition for seeding; with ground drive there is no seeding ON / OFF key – the work switch and driving start seeding |
| Fan, monitoring | fan speed min / max alarm while working; meter shaft / encoder monitoring; 2 tank-empty switches |
| Tank content, tank scale | how much was filled in, minus the amount applied, shown on the main screen (shared or per tank); whole-tank weighing with load cells and a **NAU7802** (informational) |
| Machine profile | the calibration table is **replaceable**: download as CSV from the web, edit in Excel, upload (up to 16 crops, 1–3 variants each); one key back to the built-in Accord table |
| Calibration (crank test) | built-in Accord table (14 crops), **revolutions per 1/10 ha adjustable per machine** (default 85); with a motor: hold-to-run (VT key, phone, button on the machine), can be interrupted and continued, partial weighings, kg/revolution from the counted revolutions; feedback with the work lamp, the buzzer and the phone |
| Scale, pressure | HX711 + 50 kg cell ("bucket") for the crank test; ADS1115 + coulter pressure sensor (bar on the main screen) |
| Lamps, hydraulics, oil cooling | 2 work lamps, unfold ↔ marker diverter valve, oil cooler with 2 DS18B20s, automatic / manual fan, **reverse blowing** (relay 7) with a safe sequence |
| ISOBUS start | delayed log-on (slower terminals, e.g. Müller), automatic re-log-on, web "ISOBUS reconnect" key |
| AUX-N (joystick) | seeding ON / OFF, meter 1 / 2, automatic sections, rate + / − / 100%, crank test (hold), lamp 1 / 2, unfold / marker, reverse blowing, acknowledge; assignments are kept per device. The **Touch Joystick** ([Aix-N_Isobus_-Touch_Joystick](https://github.com/davidbalogh92/Aix-N_Isobus_-Touch_Joystick)) shows the function's icon, name and on / off state on its keys (PGN 0xFFA5, `protocol/aux_label_protocol.h`) |
| External display | 5" display next to the machine ([Isobus_ExtDisplay_esp32](https://github.com/davidbalogh92/Isobus_ExtDisplay_esp32)) on the same ISOBUS (Proprietary A, `docs/ext_display_spec.md`): tank, lamps, Wi-Fi, fan speed and the full crank test; STOP / heartbeat loss stops the motor at once |
| Wi-Fi service mode | Wi-Fi (AP) is **off by default**; switched on from the VT menu, the external display, the web (over Ethernet) or by holding the IN8 button for 3 s at power-up; switches itself off after the set idle time and when the machine is lowered |
| Operation | VT (ESC-style icons, grey background), web (Ethernet always, Wi-Fi in service mode), **Windows program SeederVT**, OTA updates |
| Language | **Hungarian and English**: the controller asks the terminal for its language (ISOBUS Language Command). A terminal set to Hungarian gets the Hungarian user interface; any other language – or a terminal that sends no language – gets **English**. The web and the Windows program follow the same language. Settings → System → **Language** can force Hungarian or English |

### Language

* The firmware contains the VT object pool twice (Hungarian and English, same objects). Before the upload the
  controller requests the terminal's language; if it does not answer within 3 s, the English pool is used.
  If the operator changes the language on the terminal later, the controller reconnects with the other pool.
* The web and the Windows program show the controller's language (the Windows program can also be set to
  Hungarian / English on its System tab). Status messages, alarms, parameter names and help texts are translated;
  the controller's event log stays in Hungarian.
* Without a terminal (bench, web only) the language stays as it was; set Settings → System → Language to
  English to force it.

### Terminal screens

| Main screen (motor drive) | Main screen (ground drive) | Functions |
|---|---|---|
| ![](docs/vt_preview/01_fokepernyo.png) | ![](docs/vt_preview/01b_fokepernyo_talajhajtas.png) | ![](docs/vt_preview/02_funkciok.png) |

| Settings menu | Crank test | Diagnostics |
|---|---|---|
| ![](docs/vt_preview/05_menu.png) | ![](docs/vt_preview/06_leforgatas.png) | ![](docs/vt_preview/07_diagnosztika.png) |

The images are rendered from the generated object pool in the Müller BASIC layout (400×400 mask, 120×80 soft keys).
On terminals of other sizes (e.g. Müller / Dammann HD12, Touch1200) the firmware rescales the pool during upload.

### Firmware files and installation

After every push to `main`, GitHub Actions builds the firmware and publishes it in the **"legujabb"** release:

* `VETOGEP_WAVESHARE_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin` – Waveshare board
* `VETOGEP_RCV17_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin` – RCv1.7 board (the two are not interchangeable)
* `RCV17_ELSO_FELTOLTES.zip` – first flash of a new RCv1.7 board (burns the 3.3 V flash eFuse)
* `VETOGEP_WINDOWS_vXXX.exe` – Windows program SeederVT (single file, no installation, no .NET needed)

**First flash (USB):** <https://espressif.github.io/esptool-js/> → Connect → `FULL_0x0.bin` at address **0x0** →
Program.

**Update (OTA):** over Ethernet at <http://192.168.5.130>, or switch on Wi-Fi service mode (VT menu → Wi-Fi),
connect to `VETOGEP-xxxx` (default password `12345678`) and open <http://192.168.4.1> → System → Firmware update →
`…_OTA.bin`. The OTA page rejects FULL files; a faulty new firmware rolls back to the previous one.

**Windows program (SeederVT):** connects over Ethernet (AgIO network, 192.168.5.130) or the controller's Wi-Fi
(192.168.4.1). *Terminal* shows exactly the VT screen (mouse / touch / F1–F10), independently of the tractor's
terminal; plus diagnostics with AUX-N test keys, log, recording (CSV, trend) and system (OTA, export / import).

**Web interface:** work, settings, calibration (crank test with a large counter and hold-to-run key, table, scale,
wheel sensor, pressure), counters, diagnostics, system.

---

## Magyar

Saját ISOBUS munkagép-vezérlő (ECU) **Accord-típusú, térfogatos (változó volumenű) adagolós**
vetőgéphez. A Müller (és más ISO 11783 VT3+) terminálon saját kezelőfelülettel jelenik meg,
Task Controllerrel együttműködik (TC-BAS / TC-SEC / TC-GEO), és Wi-Fi-n webes felülete is van.
Az alapokat a permetező-vezérlő adja (paraméterrendszer, web, OTA, tesztek), a VT stílusa és az
ikonok az ESC vetőgép-monitorból jönnek.

> ⚠️ **Fejlesztés alatt.** A firmware tesztpadon, valódi terminállal, joystickkal és adagolóhajtással működik. **A vetőgépvezérlő
> még nem vett részt valós terepi teszten – eddig csak tesztpadon működött.** A
> **doboz (tokozás), a tápellátás, a biztosítékok és a gépi / traktoros kábelezés még készül** – a mostani
> összeállítás tesztpad, még nem végleges gépi beépítés.
>
> 📖 **Használati útmutató hamarosan készül.**

#### Mielőtt megépíted, kérlek olvasd el

Ez egy hobbi projekt, abban a reményben osztom meg, hogy másnak is hasznos lehet. **Nem minősített (AEF) ISOBUS
termék**, és az, hogy az én gépeimmel működik, nem garancia arra, hogy a tiéddel is fog.

A vezérlő és a firmware önmagában nem elég a sikerhez. Nálam a legtöbb gondot nem a szoftver okozta, hanem a
bekötés: a CAN-H és a CAN-L nem ugyanazon a lábon volt a joystickon és a vezérlő kábelkötegén, és a busz lezárása
(a 120 Ω-os ellenállások) sem volt jó. Mielőtt valódi gépre kötöd, győződj meg róla, hogy ismered a kábelköteged
lábkiosztását, és **mérd ki a buszt** (kikapcsolt állapotban CAN-H és CAN-L között kb. 60 Ω legyen).

A megépítés, a bekötés és a használat – különösen gyári vezérlőkre és gépekre – **mindenkinek a saját felelőssége**.
Más gépéért, vezérlőjéért vagy eszközéért, illetve a használatból eredő következményekért felelősséget nem tudok
vállalni. Ha bizonytalan vagy, először tesztpadon próbáld ki, ne kint a gépen.

A lenti licenc a szoftverre vonatkozik. A **hardver oldal – az alkatrészek kiválasztása, a tápellátás, a biztosítékok,
a kábelek, a csatlakozók, a járműbe / gépre történő villamos beépítés, és ennél a vezérlőnél a meghajtott kimenetek
(adagolómotorok, kuplungok, relék, szelepek) – annak a dolga és felelőssége, aki megépíti.** A hibás bekötés vagy a
hiányzó biztosíték elektronikai kárt, akár tüzet is okozhat. Ha nem vagy biztos a járművillamosságban, végeztesd vagy
ellenőriztesd a beépítést szakemberrel. A megépítésből, bekötésből, beépítésből vagy a gép mozgatásából eredő kárért,
tűzért vagy sérülésért felelősséget nem vállalok.

### Mit tud

| Terület | Funkció |
|---|---|
| Gép | munkaszélesség (alap 6 m), 1–2 adagoló, 1–2 tartály(rekesz), 1–2 szakasz; két adagolónál bal/jobb félszélesség vagy első/hátsó sor (mindkettő a teljes szélességet veti) |
| Hajtás | **talajhajtás + elektromágneses kuplung** adagolónként (áram alatt hajt / old), vagy **elektromos motor** enkóderrel (alap 50 imp/ford), PWM min/max, rámpák, PI + előrecsatolás. Motorok: **adagolónként saját motor**, vagy **egy motor hajtja mindkét adagolót** (a kuplungok maradnak, azokkal kapcsol). Hajtás típusa: **talajhajtás + kuplung**, **elektromos – PWM motorvezérlő** (bekötés: csak PWM / PWM + DIR – Cytron MD13S, MDD10A, SmartDriveDuo, Pololu G2 / PWM + PWM – IBT-2, BTS7960) vagy **elektromos – Keya CAN-motor** (saját fordulatszabályzású „All-in-One” vetőmotor az ISOBUS-szal közös CAN-en). Irányváltásnál 100 ms holtidő, PWM-frekvencia állítható |
| Beszorulás | elektromos hajtásnál a vezérlő figyeli, hogy a motor forog-e (enkóder / Keya pozíció). **Visszafordítás bekapcsolva** (csak irányváltós bekötésnél): megáll → a beállított szöggel visszafordít → újra előre, legfeljebb a beállított számú próbával; ha nem szabadul, megáll és riaszt. **Kikapcsolva:** azonnal megáll és riaszt. **Próba felület** álló gépen (VT: Beállítások → Hajtás → Motorvezérlő → próba gomb; web: Kalibrálás → Visszafordítás) – kiírja a ténylegesen mért visszafordulást. **Terhelési mutató**: a PWM és a fordulat viszonyából, növényenként tanult alapszinthez képest (100 % = szokásos) |
| Keya CAN-motor | 11 bites keretek a közös 250 kbit/s-os buszon, motoronként saját cím (1. / 2. adagoló: node 1 / 2); a vezérlő fordulatot küld, a pozícióból „virtuális enkódert” képez (a leforgatás, beszorulás, mennyiség-elszámolás változatlanul működik), figyeli a hibabiteket (jeladó, túl-/alacsony feszültség, túláram) és a kapcsolatot (riasztás), szívverést küld. **Beállító mód** a weben (Kalibrálás → Keya): a gyári 500 kbit/s-os motorra beírja az új címet és a 250 kbit/s-ot – csak asztalon, egyedül a buszon |
| Adagolás | előírt mennyiség adagolónként (kg/ha), ±% léptetés; elektromos hajtásnál a kg/ha a leforgatásból kapott kg/fordulattal motorfordulatra számolva; a leforgatott adagoló adatai (kg/fordulat + előírt érték) **egy gombbal átmásolhatók a másik adagolóra** (bármelyik irányban) |
| Motor önhangolás | elektromos hajtásnál, álló gépen: a vezérlő kiméri az indulási és megállási PWM-et, a fordulatot 25 / 50 / 75 / 100% PWM-en és a reakcióidőt, ebből javasolja a „fordulat 100% PWM-nél”, a PWM minimum és a szabályzási állandó értékét; elfogadás után a beállításokba kerül, utána kézzel állítható (VT: Beállítások → Hajtás → önhangolás gomb; web: Kalibrálás → Motor). A PWM a VT Diagnosztikán és az önhangolás oldalon is látszik |
| Kézi adagolás | elektromos hajtásnál AUTOMATA ↔ KÉZI: kézi módban a +/− a motorfordulatot lépteti, a sebességtől függetlenül (a vetés feltételei továbbra is kellenek) |
| Csőfeltöltés | elektromos hajtásnál induláskor (gép leengedése / vetés BE álló gépnél) a motor a beállított „feltöltési sebességgel” előre adagol, majd „START – indulhatsz” várakozás – sarkoknál nem marad ki a vetés |
| Szakaszvezérlés | a kezelő 2 független adagoló gombja + automata szakaszolás. **Forrás választható: Nincs / ISOBUS Task Controller (TC-SEC) / AgOpenGPS.** 1 szakasznál (pl. 6 m, 2 adagoló) az automata mindkét adagolót együtt kapcsolja, a kezelő gombjai továbbra is külön működnek. A tehetetlenség BE/KI csak az ISOBUS TC-nek szól (AgOpenGPS-nél az előretekintést ott kell beállítani) |
| AgOpenGPS | Ethernetes panelen (Waveshare) gépmodulként jelenik meg az AgIO-ban (5.7.2, 6.3.3, 6.7): **sebesség** (PGN 254), **szakaszok** (PGN 239), **festés / munkakapcsoló** (PGN 234: gép lent = főkapcsoló BE; zöld = automata, sárga = kézi). Leengedéskor 3 BE csomag, utána csend (az AgOpenGPS-ben kézzel leállítható), kiemelve KI 500 ms-onként. Fix IP (alap 192.168.5.130, az AgIO alhálózat-állítása átírja) vagy DHCP. Az autokormány-modulhoz (PGN 253) nem nyúl |
| Sebesség | kerékjeladó (imp/100 m, **100 m-es kalibrálás** vagy kézi megadás), ISOBUS (föld/radar/GPS, traktor kerék, gép által választott, NMEA), ISOBUS + kerék tartalék, **AgOpenGPS, AgOpenGPS + kerék tartalék**, szimulált sebesség; **kerék – GPS eltérés (csúszás)** kijelzés és riasztás késleltetéssel, hiszterézissel |
| Munkakapcsoló | nincs / NO / NC érintkező; ha van, a „lent” a vetés feltétele; opció: a TC automatikus szakaszvezérlésnél is számítson-e. **Talajhajtásnál nincs vetés BE/KI gomb: a munkakapcsoló és a haladás indítja a vetést** |
| Kuplung | talajhajtásnál alapból **nem old kiemeléskor / megálláskor** (kiemelt gépnél úgysem forog), csak a szakaszolás és az adagológombok kapcsolják; a régi működés („old”) beállítható |
| Turbina | imp/fordulat, min. és max. fordulat riasztás késleltetéssel; csak munka közben riaszt (munkakapcsolóval: lent + halad; nélküle: halad + vetés BE) |
| Adagolófigyelés | talajhajtásnál: ha a hajtott adagolóról a beállított időn belül nem jön impulzus → riasztás; motornál: enkóder hiány és „mennyiség nem tartható” riasztás |
| Tartályok | 2 normál kapcsoló, NO/NC menüből vagy webről, szűrési idővel. **Tartálytöltet (tájékoztató):** megadható, mennyit tankoltál (hozzáadás vagy felülírás), a vezérlő levonja a kijuttatott mennyiséget és a főképernyő tartályán mutatja a maradékot; két tartálynál közös vagy tartályonkénti mennyiség. Nem riaszt (VT: Beállítások → Tartálytöltet; web: Munka fül) |
| Gépprofil | a beállítási táblázat **cserélhető**: a weben (Kalibrálás → Táblázat) letölthető CSV-ként, Excelben átírható és visszatölthető (legfeljebb 16 növény, növényenként 1–3 változat – hajtás, cserebetét, adagolókerék –, változatonként 2–24 pont); a segéd a legfinomabb változatot választja, amelybe a kívánt mennyiség belefér. A profil a leforgatási fordulatot is megadhatja. A VT növénylistája a profilból íródik. Egy gombbal vissza a beépített Accord táblázatra |
| Leforgatás | beépített Accord beállítási táblázat (14 növény, normál és aprómag N/M hajtás), **a fordulat 1/10 ha-ra gépenként állítható** (alap 85 → 85 / 42,5 / 17 fordulat), várható tömeg, új skála és kg/fordulat mentése. **Motoros hajtásnál nyomva tartásos** (VT gomb, telefon, gépre szerelt gomb az IN8-on): amíg nyomod, forog; elengedve megáll, a számláló megmarad – **megszakítható, folytatható**; a célfordulatnál magától megáll (kikapcsolható). **Részmérések** (vödrönként, max. 10, törölhetők) összeadódnak, a kg/fordulat a **ténylegesen megszámolt fordulatból** számolódik. 1 imp/ford jeladónál az első jel a nullpont, 42,5-nél a fél fordulatot a kezelő teszi rá. Visszajelzés: munkalámpa röviden villan fordulatonként, célnál gyorsan villog, majd folyamatosan világít; a panel hangjelzője; a telefonon nagy számláló, célnál piros + hang |
| Mérleg | HX711 + 50 kg-os cella („vödör”): méréshatár, tárázás, kalibrálás ismert súllyal; a leforgatásnál a tömeg egy gombbal átvehető (alapból kikapcsolva) |
| Nyomás | ADS1115 + lenyomatási nyomásszenzor: méréshatár (pl. 250 bar), jel 0–5 / 0,5–4,5 / 0,5–5 / 0–4,5 V, **egypontos kalibrálás** ismert nyomáson; bekapcsolva piktogram + bar a főképernyőn (alapból ki) |
| Lámpák | 2 munkalámpa külön kapcsolva (alapból ki) |
| Funkcióváltó | hidraulika terelőszelep: szétnyitás ↔ nyomjelző (alapból ki) |
| Olajhűtés | 2 db DS18B20 (olajtartály, hűtő kimenet), ventilátor BE a felső, KI az alsó hőfoknál; automata és kézi mód, túlmelegedés riasztás; **visszafúvás** (relé 7: motor polaritásváltó vagy hidraulika irányváltó): kézi gomb vagy időzített (perc), biztonságos sorrend: leállás → irányváltás → visszafúj → leállás → vissza |
| ISOBUS indulás | késleltetett bejelentkezés (lassabban induló terminál, pl. Müller), automatikus ismételt bejelentkezés, ha nincs terminál, VT kapcsolat újrakezdése; webes **„ISOBUS újracsatlakozás”** gomb |
| Diagnosztika | VT-n és weben: kapcsolatok (VT, TC, AgOpenGPS, Ethernet), sebességforrás, kerék / GPS, csúszás, bemenetek, kimenetek, csomagszámlálók |
| Task Controller | DDOP a beállításokból: csatlakozó (függesztett, kormányzott vonórúd csuklóponttal, vonórúd, horog, gömbfej), A/B/C/D geometria, szakaszok, adagolónként termék (bin) kg/ha előírttal; változáskor automatikus újratöltés |
| AUX-N (joystick) | VT3+ terminálon a joystick / gombdoboz gombjai a terminál **AUX hozzárendelés** menüjében köthetők: Vetés BE/KI · Adagoló 1 · Adagoló 2 · Automata szakaszolás · Előírt + · Előírt − · Előírt 100% · Leforgatás (nyomva tartva) · Lámpa 1 · Lámpa 2 · Szétnyitás/nyomjelző · Visszafúvás · Nyugtázás. A gomb lenyomása ugyanazt teszi, mint a VT-n az azonos softkey; a hozzárendelés eszközönként megmarad (újraindítás, OTA után is). VT2 terminálon a funkciók nem jelennek meg. A saját **Touch Joystick** a gombjain a hozzárendelt funkció ikonját, nevét és a kapcsolók be/ki állapotát is mutatja (a gép küldi: PGN 0xFFA5, `protocol/aux_label_protocol.h`) |
| Windows-program | **SeederVT** (`VETOGEP_WINDOWS_vXXX.exe`, telepítés nélkül fut): a **Terminál** fül pontosan a VT képét adja (ugyanabból a poolból, egérrel / érintéssel / F1–F10), mellette Diagnosztika (teljes élő állapot, változások kiemelve, AUX-N próbagombok), Napló, Felvétel (CSV, trend, riasztáskor pillanatkép) és Rendszer (OTA, beállítás export / import, lábkiosztás). ISOBUS terminál nélkül is teljes értékű kezelés |
| Kezelés | VT (softkey + gombos menü + beviteli mezők, ESC stílusú ikonok, szürke háttér), web (Etherneten mindig, WiFi-n szerviz módban: telefon / tablet), OTA frissítés, **külső kijelző** (CAN) |
| Nyelv | **magyar és angol**: a vezérlő megkérdezi a terminál nyelvét (ISOBUS Language Command). Magyar nyelvű terminálon magyar a felület, **minden más nyelvnél – vagy ha a terminál nem küld nyelvet – angol**. A web és a Windows-program ugyanezt a nyelvet használja. Beállítások → Rendszer → **Nyelv / Language**: Automatikus (alap) / Magyar / English |
| Külső kijelző | a gép mellé szerelt 5"-os kijelző ([Isobus_ExtDisplay_esp32](https://github.com/davidbalogh92/Isobus_ExtDisplay_esp32)) ugyanazon az ISOBUS-on, Proprietary A üzenetekkel (`docs/ext_display_spec.md`, protokoll: `protocol/ext_display_protocol.h` – a kijelző repó változatlan másolata). 1. kör: képességek (5 s), gépállapot / szívverés (200 ms: munkakapcsoló, mozog, adagolás, WiFi, lámpák, sebesség), a kijelző szívverésének figyelése (1 s időkorlát, STOP gomb → a motoros leforgatás / önhangolás / beszorulás-próba azonnal leáll), nyugta minden parancsra, **munkalámpák** (ki / be / vált), **WiFi szerviz mód**, **tartálytöltet** (beállít / hozzátankol / nulláz, 0xA0 állapot). A leforgatás üzenetekre egyelőre „tiltva, a funkció nincs” a válasz (2. kör). Ha a kijelző nincs a buszon, minden úgy működik, mint eddig |
| WiFi szerviz mód | a WiFi (AP) **alapból KI**; bekapcsolás: VT menü → **WiFi**, külső kijelző, web (Etherneten), vagy az IN8 gomb bekapcsoláskori 3 s-os nyomva tartása. Magától kikapcsol a beállított tétlenség után (alap 20 perc, 5–60, Beállítások → Rendszer), kliens csatlakozása vagy OTA alatt nem. Aktív munkakapcsolónál nem kapcsolható be, és a gép leengedésekor lekapcsol. A főképernyő bal felső sarkában ikon a hátralévő perccel. A web Etherneten (192.168.5.130) mindig elérhető |
| Külső kijelző | CAN-en (Proprietary A, `docs/ext_display_spec.md`): tartály, lámpák, WiFi, turbina fordulat (ha van min. / max. riasztási határ), és a **teljes leforgatás** – ugyanaz a leforgatás, mint a VT-n és a weben (adagoló, fordulatszám, nullázás, részmérések, mérleg, mentés, másolás); motoros hajtásnál a kijelző Forgat / START gombja nyomva tartva forgat, elengedésre, STOP-ra vagy 600 ms szívverés-kimaradásra megáll |
| Tartálymérleg | az egész géptartály tömege mérlegcellákkal, **NAU7802** erősítő az I2C buszon (0x2A, 3,3 V; mindkét panelen, nem kell szabad láb). Csak tájékoztató (főképernyő, web, külső kijelző), nem riaszt. Kalibrálás: tára üres tartálynál + ismert tömeg (VT: Mérés → Tartálymérleg; web: Kalibrálás → Tartálymérleg) |
| Munkalámpák | 2 db, VT softkey / külső kijelző / web; **a relé beállítható** (alap relé 4 / 5, Beállítások → Kiegészítők, csak weben) |

### A terminál képernyői

A képek a generált object poolból készülnek (`docs/vt_preview/`), a Müller BASIC elrendezésében
(400×400 maszk, 120×80 softkey: az első 5 gomb a jobb oszlop, a többi a bal).

| Főképernyő (motoros hajtás) | Főképernyő (talajhajtás) | Funkciók |
|---|---|---|
| ![](docs/vt_preview/01_fokepernyo.png) | ![](docs/vt_preview/01b_fokepernyo_talajhajtas.png) | ![](docs/vt_preview/02_funkciok.png) |

| Beállítás menü | Leforgatás | Diagnosztika |
|---|---|---|
| ![](docs/vt_preview/05_menu.png) | ![](docs/vt_preview/06_leforgatas.png) | ![](docs/vt_preview/07_diagnosztika.png) |

| Motor önhangolás | Tartálytöltet | Beállítás-csoport (Hajtás) |
|---|---|---|
| ![](docs/vt_preview/08_onhangolas.png) | ![](docs/vt_preview/09_tartalytoltet.png) | ![](docs/vt_preview/05_menu_drive.png) |

**Főképernyő softkey-ek, motoros hajtás** – jobb oszlop: Vetés BE/KI · 2. adagoló · + · − · Beállítások;
bal oszlop: 1. adagoló · 100% · AUTOMATA/KÉZI · Funkciók · Csőfeltöltés.
**Talajhajtás** – nincs vetés gomb (a munkakapcsoló indít), nincs +/− és 100% (a dózist a váltó adja):
jobb oszlop: 2. adagoló (kuplung) · automata szakaszolás · leforgatás · Beállítások; bal: 1. adagoló · Funkciók.
A főlapon talajhajtásnál a **beállított kg/ha** látszik, „cél” sor nélkül.
Az automata szakaszolást a navigáció (TC vagy AgOpenGPS) kapcsolja: a gép kezelői gomb nélkül átveszi
és kijelzi; a saját gombbal a kezelő kézire válthat.
**Funkciók:** vissza · automata szakaszolás · leforgatás · nyugtázás · visszafúvás · lámpa 1/2 ·
szétnyitás/nyomjelző · hűtő (automata → kézi BE → kézi KI). A gombok csak a bekapcsolt kiegészítőknél
jelennek meg. **Menü:** Leforgatás · Számlálók · Tartálytöltet · Diagnosztika elöl, utána a beállítás-csoportok
(Adagolás · Gép, geom. · Hajtás · Turbina · Mérés · Kapcsolók · Szakaszolás · Szerviz). **A hajtás kiválasztása:**
Menü → Hajtás, motor → Hajtás oldal → Hajtás = Talaj+kuplung / Elektr. PWM / Elektr. Keya; ugyanitt a motorok száma és
a PWM motorvezérlő bekötése. A Hajtás csoport almenüjében csak a választott hajtás oldalai látszanak (Motorszabályzás,
Beszorulás, Keya CAN-motor). A több oldalas csoport
almenüt nyit (oldalanként ikon, cím és a fő beállítások), az egyoldalas közvetlenül az oldalt. A web ugyanezt a
csoportosítást követi.

**Adagoló ikon:** kész · hajt · lekapcsolva (szakasz/gomb) · hiba · áll. Az állapotsor: VETÉS KI /
GÉP KIEMELVE / ÁLL / VETÉS / CSŐFELTÖLTÉS / START, figyelmeztetésnél a hiba szövege; a parancsok
visszajelzése (pl. „Leforgatás csak álló gépnél”) 4 másodpercig látszik.

A képek pontos pixelméretű 8 bites képek a szürke háttérre simítva, így a BASIC terminálon
nincs VT-oldali méretezés. Más méretű terminálon (pl. Müller / Dammann **HD12, Touch1200**) a firmware
feltöltéskor maga méretezi át a poolt: a maszk tartalma a maszk szélességével arányos, a fontok a
legközelebbi támogatott méretre állnak, a softkey-ikonok pedig a gomb kisebbik oldalához igazodnak,
középre zárva – így négyzetes vagy más arányú gombon sem lógnak ki. PC-s szimulációval 400 (120×80),
480 (80×80) és 600 px (100×64) terminálra ellenőrizve. A pool verziócímkéje a tartalomból képződik.

### Panelek és bekötés

A firmware a **Waveshare ESP32-S3-ETH-8DI-8RO-C** panelre készül (a korábbi AgIsoAuxInputs változatot már nem fejlesztjük).

#### Waveshare ESP32-S3-ETH-8DI-8RO-C (16 MB) – minden funkcióval

| Láb / csatlakozó | Funkció | Megjegyzés |
|---|---|---|
| CAN TX / RX – GPIO17 / GPIO18 | ISOBUS 250 kbit/s | -C változat beépített adó-vevője |
| IN1 – GPIO4 | Kerékjeladó | optós bemenet |
| IN2 – GPIO5 | Turbina fordulat | |
| IN3 – GPIO6 | 1. adagoló: tengelyjeladó vagy motorenkóder | |
| IN4 – GPIO7 | 2. adagoló: tengelyjeladó vagy motorenkóder | |
| IN5 – GPIO8 | Munkakapcsoló (gép lent) | NO / NC beállítás |
| IN6 – GPIO9 | 1. tartály leürülésgátló | NO / NC |
| IN7 – GPIO10 | 2. tartály leürülésgátló | NO / NC |
| IN8 – GPIO11 | **Leforgató nyomógomb a gépen** | NO gomb, Beállítások → Kapcsolók. **Bekapcsoláskor 3 s-ig nyomva tartva: WiFi szerviz mód BE** (vészmegoldás) |
| Relé 1 / 2 | 1. / 2. adagoló kuplung | TCA9554 P0 / P1 (I2C 0x20, SDA 42 / SCL 41) |
| Relé 3 | Nyitás / nyomjelző terelőszelep | P2 |
| Relé 4 / 5 | 1. / 2. munkalámpa | P3 / P4 |
| Relé 6 | Hűtőventilátor | P5 |
| Relé 7 | **Hűtőventilátor irányváltó (visszafúvás)** | P6 – motor polaritásváltó vagy hidraulika irányváltó |
| Relé 8 | Tartalék | P7 |
| GPIO47 / GPIO48 | 1. / 2. adagolómotor PWM (IBT-2: RPWM) | Cytron / Pololu PWM bemenet |
| GPIO21 / GPIO45 | 1. / 2. motor DIR (PWM+DIR) vagy LPWM (IBT-2) | csak irányváltós bekötésnél; GPIO45 indításkor strapping láb – a vezérlő bemenete ne húzza fel |
| GPIO1 / GPIO2 | HX711 adat / órajel (leforgatási mérleg) | |
| GPIO3 | DS18B20 × 2 (1-Wire) | 4,7 kΩ felhúzó a 3,3 V-ra |
| ADS1115 (külső, 5 V, szintillesztővel) | A0 nyomás · A1–A2 motoráram · A3 tartalék | |
| GPIO12–16 (belső) | W5500 Ethernet | AgOpenGPS / AgIO hálózat, web kábelen is |
| GPIO46 (belső) | Hangjelző | leforgatás: fordulatonként rövid, célnál hosszú |

Ugyanez a táblázat a webes felületen is látszik (Rendszer → Lábkiosztás), mindig a futó panelé.

A két DS18B20 sorrendje a ROM-azonosítójuk szerint alakul; ha fordítva látszik, Beállítások →
Olajhőmérséklet → „hőmérők felcserélése”.

**A kimenetek** csak az első vezérlési ciklus után kapnak meghajtást, induláskor a vetés KI
(kuplungok a beállított típus szerint „old”, motor 0 %).

#### ESP32S3 RCv1.7 (AgOpenGPS Rate Controller panel) – második, kisebb tudású panel

Ugyanaz a firmware (VT, web, AgOpenGPS, Keya, külső kijelző), a panel adott lábaival: 2 motor enkóderrel
(a panel TB67H451 H-hídjai: Motorvezérlő = PWM + PWM; a H2-n külső Cytron: PWM + DIR, IBT-2: PWM + PWM), 2 tartály,
munkakapcsoló, kerék- / turbina-jeladó, leforgató gomb, mérleg (HX711) és 2 hőmérő (olajhűtés) a szabad 3,3 V-os
lábakon, 8 kimenet a PCA9685-ön, nyomás, Ethernet. Nincs hangjelző.
Kiadás: `VETOGEP_RCV17_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin`; új, nyers panel első feltöltése (eFuse 3,3 V):
`RCV17_ELSO_FELTOLTES.zip` Windows-szkript. Lábkiosztás, eFuse és bekötés:
[docs/HARDVER_RCV17_HU.md](docs/HARDVER_RCV17_HU.md).

### Telepítés

A GitHub Actions minden `main` ágra küldött változásnál lefordítja a firmware-t és a
**„legujabb”** kiadásba teszi:

* `VETOGEP_WAVESHARE_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin` – Waveshare panel
* `VETOGEP_RCV17_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin` – RCv1.7 panel (a kettő nem cserélhető fel)

**Első telepítés USB-n:** https://espressif.github.io/esptool-js/ → Connect → a `FULL_0x0.bin`
fájl **0x0** címre → Program.

**Frissítés:** Etherneten a http://192.168.5.130, vagy WiFi-n: kapcsold be a WiFi szerviz módot (VT menü →
WiFi), csatlakozz a `VETOGEP-xxxx` hálózathoz (jelszó alapból `12345678`), nyisd meg a http://192.168.4.1
címet → Rendszer → Firmware frissítés → `…_OTA.bin`. A FULL fájlt
az OTA oldal elutasítja. Hibás új firmware esetén a bootloader visszaáll az előzőre.

### Nyelv (magyar / angol)

* A firmware-ben a VT object pool kétszer van meg (magyar és angol, azonos objektumokkal). Feltöltés előtt a
  vezérlő lekéri a terminál nyelvét; ha 3 s-on belül nem válaszol, az angol pool megy fel. Ha a kezelő később
  átállítja a terminál nyelvét, a vezérlő a másik poollal újracsatlakozik (a terminál mindkettőt tárolhatja).
* A web és a Windows-program a vezérlő nyelvét mutatja (a Windows-program a Rendszer fülön magyarra / angolra
  is állítható). Az állapotsor-üzenetek, riasztások, paraméternevek és súgók is fordítva jönnek; a vezérlő
  eseménynaplója magyar marad.
* Terminál nélkül (asztali próba, csak web) a nyelv marad, ami volt; angolra a Beállítások → Rendszer → Nyelv
  = English állítja.
* A diagnosztikán látszik a terminál nyelvkódja és a feltöltött pool nyelve.

### Windows-program (SeederVT)

A kiadásban: `VETOGEP_WINDOWS_vXXX.exe` – egyetlen fájl, telepítés és .NET nélkül fut (Windows 10/11, 64 bit).
Kapcsolódás: Ethernet (AgIO hálózat) **192.168.5.130**, vagy a vezérlő Wi-Fi-jén (`VETOGEP-xxxx`, szerviz módban) **192.168.4.1**.

* **Terminál** – ugyanaz a felület, mint az ISOBUS terminálon: a program a vezérlőtől tölti le az object poolt,
  és a vezérlőben futó második („virtuális”) VT-felület állapotát rajzolja ki. Saját lapállása van, így a
  traktor terminálja és a PC egyszerre, egymástól függetlenül kezelhető. Softkey: kattintás vagy F1–F10;
  a leforgatás gombja nyomva tartásos.
* **Diagnosztika** – a teljes élő állapot mezőnként (szűrhető, a változó értékek kiemelve), összefoglaló
  (ISOBUS, AgOpenGPS, sebesség, AUX-N), ISOBUS újracsatlakozás, nyugtázás, **AUX-N próbagombok**.
* **Napló** – a vezérlő naplója + a program saját eseményei (kapcsolat, riasztások), mentés fájlba.
* **Felvétel** – CSV felvétel választható jelekkel, trend, riasztáskor automatikus pillanatkép.
* **Rendszer** – kapcsolat, OTA frissítés, beállítások export / import, újraindítás, lábkiosztás.

### Webes felület

Szürke téma, hat fül: **Munka** (vetés, adagolók, sebesség, turbina, kiegészítők, visszafúvás) ·
**Beállítások** (a paraméterek csoportokban, a kikapcsolt kiegészítők és a nem releváns mezők
rejtve; az ISOBUS-ra, ill. az AgOpenGPS-re vonatkozók címkével jelölve) · **Kalibrálás** (leforgatás
nagy számlálóval, nyomva tartásos gombbal és részmérésekkel; beállítási táblázat, mérleg, kerékjeladó,
nyomás) · **Számlálók** · **Diagnosztika** (ISOBUS + újracsatlakozás, AgOpenGPS / Ethernet, **WiFi szerviz
mód** ki/be, **külső kijelző** kapcsolat és számlálók, sebesség és csúszás, bemenetek / kimenetek) · **Rendszer** (hardver, lábkiosztás, export/import, OTA, napló).
Ethernetes panelen a web a kábelen is elérhető (pl. http://192.168.5.130).

---

## Development / Fejlesztés

PlatformIO + ESP-IDF (`platformio.ini`: `waveshare_8di8ro`, `rcv17_16mb`),
[AgIsoStack++](https://github.com/Open-Agriculture/AgIsoStack-plus-plus) (pinned commit; a small thread-safety fix is
applied at build time by `tools/pio_patch_agisostack.py` – see [CLAUDE.md](CLAUDE.md)). Code comments and docs are in
Hungarian. / A kód-megjegyzések és a dokumentáció magyarul vannak.

```
python tools/gen_params.py                 # parameter table → include/seeder/params_gen.hpp + docs/PARAMETEREK_HU.md
python tools/pool/generate_pool.py --preview   # VT object pool (Hungarian + English) + vt_ids.hpp + previews
python tools/gen_i18n.py                   # English dictionary → firmware, web/index.html, Windows program
python -m unittest discover -s tests/python    # pool and release tests
cmake -S host -B build-host && cmake --build build-host -j && ctest --test-dir build-host --output-on-failure
```

* `tools/params_def.py` – every parameter in one place (VT, web, NVS and docs are generated from it) / minden paraméter egy helyen
* `src/core` – portable controller core (speed, metering, motor regulation, pre-fill, monitoring, crank test, scale,
  pressure, cooling), unit-tested on the PC (`tests/host/test_core.cpp`) / hordozható vezérlőmag, PC-n tesztelve
* `src/app` – ISOBUS layer: VT user interface, TC client (DDOP), web API / ISOBUS réteg
* `src/esp` – board profiles, I/O, Wi-Fi, OTA, NVS / panelprofilok, I/O
* `tests/host/isobus_sim.cpp` – full ISOBUS simulation on a virtual CAN (VT + TC server) / teljes ISOBUS-szimuláció
* `tests/host/web_demo.cpp` – the web interface on a PC (`-DSEEDER_WEB_DEMO=ON`, then `web_demo 8080`)
* `tests/host/virtual_implement.cpp` – virtual implement: the seeder as a PC program on a real terminal such as
  AgIsoVirtualTerminal, without hardware, over a TCP hub or a CANlink (`-DSEEDER_VIRTUAL_IMPLEMENT=ON`, then
  `virtual_seeder --interface 127.0.0.1:30004`; `--speed 8` if there is no tractor on the bus). Hub, terminal and
  virtual tractor: [try ISOBUS at home](https://gunicsba.github.io/ISOBUS/otthoni_proba_en.html) / virtuális munkagép:
  a vetőgép PC-s programként egy valódi terminálon, hardver nélkül
  ([ISOBUS otthoni próba](https://gunicsba.github.io/ISOBUS/otthoni_proba_hu.html))

Parameters / a paraméterek leírása: [docs/PARAMETEREK_HU.md](docs/PARAMETEREK_HU.md).

**Licence / Licenc:** [GNU GPL v3](LICENSE) (see also [NOTICE](NOTICE)) – free to use, modify and share; modified
versions that are distributed must stay open under the same licence. Provided **without any warranty and without
liability** (GPL sections 15–16). Third-party components keep their own licences. /
Szabadon használható, módosítható és továbbadható; a továbbadott módosított változatnak is nyíltnak kell maradnia,
ugyanezzel a licenccel. **Garancia és felelősségvállalás nélkül** (GPL 15–16. pont). A külső könyvtárakra a saját
licencük vonatkozik.

**Készítette / Made by:** Balogh Dávid & Claude
