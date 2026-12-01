# Vetőgép ISOBUS vezérlő – ESP32-S3 (v2)

Saját ISOBUS munkagép-vezérlő (ECU) **Accord-típusú, térfogatos (változó volumenű) adagolós**
vetőgéphez. A Müller (és más ISO 11783 VT3+) terminálon saját kezelőfelülettel jelenik meg,
Task Controllerrel együttműködik (TC-BAS / TC-SEC / TC-GEO), és Wi-Fi-n webes felülete is van.
Az alapokat a permetező-vezérlő adja (paraméterrendszer, web, OTA, tesztek), a VT stílusa és az
ikonok az ESC vetőgép-monitorból jönnek.

## Mit tud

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
| Külső kijelző | a gép mellé szerelt 5"-os kijelző ([Isobus_ExtDisplay_esp32](https://github.com/davidbalogh92/Isobus_ExtDisplay_esp32)) ugyanazon az ISOBUS-on, Proprietary A üzenetekkel (`docs/ext_display_spec.md`, protokoll: `protocol/ext_display_protocol.h` – a kijelző repó változatlan másolata). 1. kör: képességek (5 s), gépállapot / szívverés (200 ms: munkakapcsoló, mozog, adagolás, WiFi, lámpák, sebesség), a kijelző szívverésének figyelése (1 s időkorlát, STOP gomb → a motoros leforgatás / önhangolás / beszorulás-próba azonnal leáll), nyugta minden parancsra, **munkalámpák** (ki / be / vált), **WiFi szerviz mód**, **tartálytöltet** (beállít / hozzátankol / nulláz, 0xA0 állapot). A leforgatás üzenetekre egyelőre „tiltva, a funkció nincs” a válasz (2. kör). Ha a kijelző nincs a buszon, minden úgy működik, mint eddig |
| WiFi szerviz mód | a WiFi (AP) **alapból KI**; bekapcsolás: VT menü → **WiFi**, külső kijelző, web (Etherneten), vagy az IN8 gomb bekapcsoláskori 3 s-os nyomva tartása. Magától kikapcsol a beállított tétlenség után (alap 20 perc, 5–60, Beállítások → Rendszer), kliens csatlakozása vagy OTA alatt nem. Aktív munkakapcsolónál nem kapcsolható be, és a gép leengedésekor lekapcsol. A főképernyő bal felső sarkában ikon a hátralévő perccel. A web Etherneten (192.168.5.130) mindig elérhető |
| Külső kijelző | CAN-en (Proprietary A, `docs/ext_display_spec.md`): tartály, lámpák, WiFi, turbina fordulat (ha van min. / max. riasztási határ), és a **teljes leforgatás** – ugyanaz a leforgatás, mint a VT-n és a weben (adagoló, fordulatszám, nullázás, részmérések, mérleg, mentés, másolás); motoros hajtásnál a kijelző Forgat / START gombja nyomva tartva forgat, elengedésre, STOP-ra vagy 600 ms szívverés-kimaradásra megáll |
| Tartálymérleg | az egész géptartály tömege mérlegcellákkal, **NAU7802** erősítő az I2C buszon (0x2A, 3,3 V; mindkét panelen, nem kell szabad láb). Csak tájékoztató (főképernyő, web, külső kijelző), nem riaszt. Kalibrálás: tára üres tartálynál + ismert tömeg (VT: Mérés → Tartálymérleg; web: Kalibrálás → Tartálymérleg) |
| Munkalámpák | 2 db, VT softkey / külső kijelző / web; **a relé beállítható** (alap relé 4 / 5, Beállítások → Kiegészítők, csak weben) |

## A terminál képernyői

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

## Panelek és bekötés

A firmware a **Waveshare ESP32-S3-ETH-8DI-8RO-C** panelre készül (a korábbi AgIsoAuxInputs változatot már nem fejlesztjük).

### Waveshare ESP32-S3-ETH-8DI-8RO-C (16 MB) – minden funkcióval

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

### ESP32S3 RCv1.7 (AgOpenGPS Rate Controller panel) – második, kisebb tudású panel

Ugyanaz a firmware (VT, web, AgOpenGPS, Keya, külső kijelző), a panel adott lábaival: 2 motor enkóderrel
(a panel TB67H451 H-hídjai: Motorvezérlő = PWM + PWM; a H2-n külső Cytron: PWM + DIR, IBT-2: PWM + PWM), 2 tartály,
munkakapcsoló, kerék- / turbina-jeladó, leforgató gomb, mérleg (HX711) és 2 hőmérő (olajhűtés) a szabad 3,3 V-os
lábakon, 8 kimenet a PCA9685-ön, nyomás, Ethernet. Nincs hangjelző.
Kiadás: `VETOGEP_RCV17_16MB_vXXX_FULL_0x0.bin` / `…_OTA.bin`; új, nyers panel első feltöltése (eFuse 3,3 V):
`RCV17_ELSO_FELTOLTES.zip` Windows-szkript. Lábkiosztás, eFuse és bekötés:
[docs/HARDVER_RCV17_HU.md](docs/HARDVER_RCV17_HU.md).

## Telepítés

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

## Windows-program (SeederVT)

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

## Webes felület

Szürke téma, hat fül: **Munka** (vetés, adagolók, sebesség, turbina, kiegészítők, visszafúvás) ·
**Beállítások** (a paraméterek csoportokban, a kikapcsolt kiegészítők és a nem releváns mezők
rejtve; az ISOBUS-ra, ill. az AgOpenGPS-re vonatkozók címkével jelölve) · **Kalibrálás** (leforgatás
nagy számlálóval, nyomva tartásos gombbal és részmérésekkel; beállítási táblázat, mérleg, kerékjeladó,
nyomás) · **Számlálók** · **Diagnosztika** (ISOBUS + újracsatlakozás, AgOpenGPS / Ethernet, **WiFi szerviz
mód** ki/be, **külső kijelző** kapcsolat és számlálók, sebesség és csúszás, bemenetek / kimenetek) · **Rendszer** (hardver, lábkiosztás, export/import, OTA, napló).
Ethernetes panelen a web a kábelen is elérhető (pl. http://192.168.5.130).

## Fejlesztés

```
python tools/gen_params.py                 # paramétertábla → include/seeder/params_gen.hpp + docs/PARAMETEREK_HU.md
python tools/pool/generate_pool.py --preview   # VT object pool + vt_ids.hpp + előnézetek
python -m unittest discover -s tests/python    # pool és kiadás tesztek
cmake -S host -B build-host && cmake --build build-host -j && ctest --test-dir build-host --output-on-failure
```

* `tools/params_def.py` – minden paraméter egy helyen (VT, web, NVS, dokumentáció ebből készül)
* `src/core` – hordozható vezérlőmag (sebesség, adagolás, motorszabályzás, feltöltés, figyelés,
  leforgatás, mérleg, nyomás, hűtés) – PC-n unit tesztelve (`tests/host/test_core.cpp`)
* `src/app` – ISOBUS réteg: VT kezelőfelület, TC kliens (DDOP), web API
* `src/esp` – panelprofilok, I/O, Wi-Fi, OTA, NVS
* `tests/host/isobus_sim.cpp` – teljes ISOBUS szimuláció virtuális CAN-en (VT + TC szerver)
* `tests/host/web_demo.cpp` – a webes felület PC-n (`-DSEEDER_WEB_DEMO=ON`, majd `web_demo 8080`)

A paraméterek leírása: [docs/PARAMETEREK_HU.md](docs/PARAMETEREK_HU.md).
