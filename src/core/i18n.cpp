#include "seeder/i18n.hpp"

#include <atomic>
#include <cstring>

namespace seeder {
namespace {
std::atomic<std::uint8_t> g_lang{static_cast<std::uint8_t>(Lang::Hu)};
}

void set_lang(Lang l) { g_lang.store(static_cast<std::uint8_t>(l)); }
Lang lang() { return static_cast<Lang>(g_lang.load()); }
const char *lang_code(Lang l) { return l == Lang::En ? "en" : "hu"; }

const char *tr_in(Lang l, const char *hu) {
    if (!hu || l == Lang::Hu || !*hu) return hu;
    std::size_t lo = 0, hi = I18N_EN_COUNT;   // bináris keresés a rendezett táblában
    while (lo < hi) {
        const std::size_t mid = (lo + hi) / 2;
        const int c = std::strcmp(I18N_EN[mid].hu, hu);
        if (c == 0) return I18N_EN[mid].en;
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return hu;
}

const char *tr(const char *hu) { return tr_in(lang(), hu); }

} // namespace seeder
