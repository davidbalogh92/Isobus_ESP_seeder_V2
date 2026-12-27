#include "seeder/i18n.hpp"

#include <atomic>
#include <cstring>

namespace seeder {
namespace {
std::atomic<std::uint8_t> g_lang{static_cast<std::uint8_t>(Lang::Hu)};
}

void set_lang(Lang l) { g_lang.store(static_cast<std::uint8_t>(l)); }
Lang lang() { return static_cast<Lang>(g_lang.load()); }
const char *lang_code(Lang l) {
    switch (l) {
    case Lang::En: return "en";
    case Lang::Ru: return "ru";
    default: return "hu";
    }
}

const char *tr_in(Lang l, const char *hu) {
    if (!hu || l == Lang::Hu || !*hu) return hu;
    const I18nPair *tab = l == Lang::En ? I18N_EN : I18N_RU;
    std::size_t lo = 0, hi = l == Lang::En ? I18N_EN_COUNT : I18N_RU_COUNT;   // bináris keresés a rendezett táblában
    while (lo < hi) {
        const std::size_t mid = (lo + hi) / 2;
        const int c = std::strcmp(tab[mid].hu, hu);
        if (c == 0) return tab[mid].tr;
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return hu;
}

const char *tr(const char *hu) { return tr_in(lang(), hu); }

} // namespace seeder
