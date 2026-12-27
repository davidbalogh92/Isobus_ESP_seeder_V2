#pragma once
// Felület nyelve (magyar / angol / orosz). A forrásban minden kezelőnek szóló szöveg magyarul van, tr()-be
// csomagolva; angol / orosz nyelvnél a generált szótár (src/core/i18n_{en,ru}_gen.cpp, forrás:
// tools/i18n/*.py, generátor: tools/gen_i18n.py) adja a megfelelőt. Ismeretlen szöveg változatlanul jön vissza.
//
// A nyelvet az alkalmazásréteg állítja (a VT nyelve vagy a „Nyelv” beállítás szerint); a magban egyetlen
// globális érték, szálbiztos (atomic). printf-formátumnál a fordítás ugyanazokat a specifikátorokat
// tartalmazza (a generátor ellenőrzi).
#include <cstddef>
#include <cstdint>
#include <string>

/// Csak jelölés a szótár-generátornak (adat, pl. beépített növénynevek): a megjelenítéskor kell tr().
#define TRN(s) s

namespace seeder {

enum class Lang : std::uint8_t { Hu = 0, En = 1, Ru = 2 };

void set_lang(Lang l);
Lang lang();
const char *lang_code(Lang l);   ///< "hu" / "en" / "ru"

/// A magyar szöveg az aktuális nyelven (a visszaadott mutató statikus, vagy maga a bemenet).
const char *tr(const char *hu);
/// A magyar szöveg a megadott nyelven.
const char *tr_in(Lang l, const char *hu);
inline std::string tr(const std::string &hu) { return tr(hu.c_str()); }

/// a generált szótár egy bejegyzése (magyar szerint rendezve, strcmp)
struct I18nPair { const char *hu; const char *tr; };
extern const I18nPair I18N_EN[];
extern const std::size_t I18N_EN_COUNT;
extern const I18nPair I18N_RU[];
extern const std::size_t I18N_RU_COUNT;

} // namespace seeder
