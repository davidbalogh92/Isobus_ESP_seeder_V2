#include "aux_n.hpp"

#include "seeder/vt_ids.hpp"
#include "aux_label_protocol.h"

#include <algorithm>
#include <cstdio>

namespace app {
namespace {
constexpr std::size_t MAX_DEVICES = 4;   // ennyi különböző AUX eszköz hozzárendelését őrizzük

void put16(std::vector<std::uint8_t> &o, std::uint16_t v) {
    o.push_back(static_cast<std::uint8_t>(v));
    o.push_back(static_cast<std::uint8_t>(v >> 8));
}
std::uint16_t get16(const std::uint8_t *p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }

const vt::AuxFunction *find_fn(std::uint16_t id) {
    for (const auto &f : vt::AUX_FUNCTIONS)
        if (f.id == id) return &f;
    return nullptr;
}
} // namespace

std::vector<std::uint8_t> aux_serialize(const std::vector<AuxDevice> &devs) {
    std::vector<std::uint8_t> o = {'A', 'X', '1', static_cast<std::uint8_t>(devs.size())};
    for (const auto &d : devs) {
        for (int i = 0; i < 8; ++i) o.push_back(static_cast<std::uint8_t>(d.name >> (8 * i)));
        put16(o, d.model);
        const std::size_t n = d.list.size() > 255 ? 255 : d.list.size();
        o.push_back(static_cast<std::uint8_t>(n));
        for (std::size_t k = 0; k < n; ++k) {
            put16(o, d.list[k].function);
            put16(o, d.list[k].input);
            o.push_back(d.list[k].type);
        }
    }
    return o;
}

bool aux_deserialize(const std::uint8_t *p, std::size_t n, std::vector<AuxDevice> &out) {
    out.clear();
    if (!p || n < 4 || p[0] != 'A' || p[1] != 'X' || p[2] != '1') return false;
    std::size_t i = 4;
    for (unsigned d = 0; d < p[3]; ++d) {
        if (i + 11 > n) return false;
        AuxDevice dev;
        for (int b = 0; b < 8; ++b) dev.name |= static_cast<std::uint64_t>(p[i + b]) << (8 * b);
        dev.model = get16(p + i + 8);
        const unsigned cnt = p[i + 10];
        i += 11;
        if (i + 5u * cnt > n) return false;
        for (unsigned k = 0; k < cnt; ++k, i += 5) dev.list.push_back({get16(p + i), get16(p + i + 2), p[i + 4]});
        out.push_back(std::move(dev));
    }
    return i == n;
}

void AuxN::set_storage(LoadBlob load, SaveBlob save) {
    std::lock_guard<std::mutex> g(mx_);
    load_blob_ = std::move(load);
    save_blob_ = std::move(save);
    loaded_ = false;
}

void AuxN::ensure_loaded() {
    if (loaded_) return;
    loaded_ = true;
    devs_.clear();
    if (!load_blob_) return;
    const auto b = load_blob_();
    if (!b.empty() && !aux_deserialize(b.data(), b.size(), devs_)) devs_.clear();
}

bool AuxN::on_input(std::uint16_t function, std::uint16_t value1) {
    const vt::AuxFunction *f = find_fn(function);
    if (!f) return false;
    std::uint16_t prev;
    {
        std::lock_guard<std::mutex> g(mx_);
        ++events_;
        last_fn_ = function;
        last_val_ = value1;
        auto it = last_.find(function);
        prev = it == last_.end() ? 0xFFFF : it->second;
        last_[function] = value1;
    }
    const bool down = value1 == 1 || value1 == 2;
    const bool was_down = prev == 1 || prev == 2;
    std::uint8_t act = 0xFF;
    if (f->softkey == vt::K_CRANK_START) {
        // nyomva tartásos: minden "nyomva" üzenet frissít (a VT gombhoz hasonlóan), elengedéskor leáll
        if (down) act = 2;
        else if (was_down && value1 == 0) act = 0;
        else if (was_down) act = 3;   // hibás / ismeretlen érték: biztonsági leállítás
    } else if (value1 == 1 && !was_down) {
        // a többi: a lenyomás pillanatában egyszer (a softkey elengedés-művelete)
        act = 0;
    }
    if (act == 0xFF) return true;
    {
        std::lock_guard<std::mutex> g(mx_);
        ++actions_;
    }
    if (action_) action_(f->softkey, act);
    return true;
}

std::vector<AuxAssignment> AuxN::load(std::uint64_t name, std::uint16_t model) {
    std::lock_guard<std::mutex> g(mx_);
    ensure_loaded();
    for (const auto &d : devs_)
        if (d.name == name && d.model == model) {
            std::vector<AuxAssignment> r;
            for (const auto &a : d.list)
                if (find_fn(a.function)) r.push_back(a);   // régi poolból maradt funkció kimarad
            return r;
        }
    return {};
}

void AuxN::store(std::uint64_t name, std::uint16_t model, const std::vector<AuxAssignment> &list) {
    std::lock_guard<std::mutex> g(mx_);
    ensure_loaded();
    AuxDevice dev{name, model, list};
    for (auto it = devs_.begin(); it != devs_.end(); ++it)
        if (it->name == name && it->model == model) {
            devs_.erase(it);
            break;
        }
    devs_.insert(devs_.begin(), dev);   // a legutóbb használt elöl
    if (devs_.size() > MAX_DEVICES) devs_.resize(MAX_DEVICES);
    ++stores_;
    if (save_blob_) save_blob_(aux_serialize(devs_));
}

std::vector<AuxDevice> AuxN::devices() {
    std::lock_guard<std::mutex> g(mx_);
    ensure_loaded();
    std::vector<AuxDevice> r = devs_;
    for (auto &d : r)   // régi poolból maradt funkció kimarad
        d.list.erase(std::remove_if(d.list.begin(), d.list.end(), [](const AuxAssignment &a) { return !find_fn(a.function); }),
                     d.list.end());
    return r;
}

void AuxN::store_all(std::vector<AuxDevice> devs) {
    std::lock_guard<std::mutex> g(mx_);
    loaded_ = true;
    // az alap a legutóbb módosítottat a végére teszi, a tárban az van elöl
    std::reverse(devs.begin(), devs.end());
    if (devs.size() > MAX_DEVICES) devs.resize(MAX_DEVICES);
    devs_ = std::move(devs);
    ++stores_;
    if (save_blob_) save_blob_(aux_serialize(devs_));
}

std::uint16_t AuxN::label_catalog(std::uint16_t function, std::uint8_t *flags) {
    std::uint8_t fl = 0;
    std::uint16_t cat = AUXL_CAT_NONE;
    switch (function) {
    case vt::AUX_MASTER: cat = AUXL_CAT_MASTER; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_METER1: cat = AUXL_CAT_METER1; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_METER2: cat = AUXL_CAT_METER2; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_SEC_AUTO: cat = AUXL_CAT_SEC_AUTO; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_RATE_PLUS: cat = AUXL_CAT_RATE_PLUS; break;
    case vt::AUX_RATE_MINUS: cat = AUXL_CAT_RATE_MINUS; break;
    case vt::AUX_RATE_RESET: cat = AUXL_CAT_RATE_100; break;
    case vt::AUX_CRANK: cat = AUXL_CAT_CRANK; fl = AUXL_FLAG_HOLD; break;
    case vt::AUX_LAMP1: cat = AUXL_CAT_LAMP1; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_LAMP2: cat = AUXL_CAT_LAMP2; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_VALVE: cat = AUXL_CAT_MARKER; fl = AUXL_FLAG_TOGGLE; break;
    case vt::AUX_COOLER_REV: cat = AUXL_CAT_FAN_REV; break;
    case vt::AUX_ACK: cat = AUXL_CAT_ACK; break;
    default: break;
    }
    if (flags) *flags = fl;
    return cat;
}

// Egy bemenethez több funkciónk is tartozhat (a terminál engedi); a joystick egy ikont tud mutatni:
// a legutóbb hozzárendeltet (a lista végén), különben a gombon felváltva villogna a kettő.
static std::uint16_t shown_function(const AuxDevice &d, std::uint16_t input) {
    std::uint16_t fn = 0xFFFF;
    for (const auto &a : d.list)
        if (a.input == input && find_fn(a.function)) fn = a.function;
    return fn;
}

void AuxN::queue_device_labels(const AuxDevice &d) {
    for (const auto &a : d.list)
        if (find_fn(a.function) && shown_function(d, a.input) == a.function) pending_.push_back({d.name, a.input, a.function});
}

bool AuxN::still_assigned(const PendingLabel &p) const {
    for (const auto &d : active_)
        if (d.name == p.name) return shown_function(d, p.input) == p.function;   // törlésnél: 0xFFFF = üres
    return p.function == 0xFFFF;
}

void AuxN::label_tick(std::uint32_t now_ms, const std::vector<AuxDevice> &active, const ResolveAddr &resolve,
                      const FnState &state, const SendFrame &send) {
    // a kapcsolók állapota a zár NÉLKÜL (a hívó a pillanatképből olvas)
    std::uint8_t st[sizeof(vt::AUX_FUNCTIONS) / sizeof(vt::AUX_FUNCTIONS[0])];
    for (std::size_t i = 0; i < sizeof(st); ++i) st[i] = state ? state(vt::AUX_FUNCTIONS[i].id) : AUXL_STATE_NONE;

    std::vector<std::uint8_t> frames;   // a küldendő keretek (a küldés is zár nélkül)
    std::size_t taken = 0;
    {
        std::lock_guard<std::mutex> g(mx_);
        ensure_loaded();
        // az aktív hozzárendelés változott: az érintett bemenetek sorban álló régi sorai törlődnek (nem villan
        // vissza a régi ikon), és azonnal megy az új címke - vagy a törlés, ha a bemenetről lekerült a funkciónk
        // (pl. a terminálon egy másik géphez rendelték)
        auto find_dev = [](const std::vector<AuxDevice> &v, std::uint64_t name) -> const AuxDevice * {
            for (const auto &d : v)
                if (d.name == name) return &d;
            return nullptr;
        };
        std::vector<std::uint64_t> names;
        for (const auto &d : active_) names.push_back(d.name);
        for (const auto &d : active) names.push_back(d.name);
        for (std::uint64_t name : names) {
            const AuxDevice *was = find_dev(active_, name), *now = find_dev(active, name);
            std::vector<std::uint16_t> inputs;
            for (const AuxDevice *d : {was, now})
                if (d)
                    for (const auto &a : d->list) inputs.push_back(a.input);
            for (std::uint16_t in : inputs) {
                const std::uint16_t a = was ? shown_function(*was, in) : 0xFFFF;
                const std::uint16_t b = now ? shown_function(*now, in) : 0xFFFF;
                if (a == b) continue;
                for (auto p = pending_.begin(); p != pending_.end();)
                    p = (p->name == name && p->input == in) ? pending_.erase(p) : p + 1;
                if (now) pending_.push_back({name, in, b});   // eltűnt eszköznek nincs mit küldeni
            }
        }
        active_ = active;
        // állapotváltás: az érintett sorok azonnal
        for (std::size_t i = 0; i < sizeof(st); ++i) {
            const std::uint16_t fn = vt::AUX_FUNCTIONS[i].id;
            auto it = fn_state_.find(fn);
            const bool changed = it != fn_state_.end() && it->second != st[i];
            fn_state_[fn] = st[i];
            if (!changed) continue;
            for (const auto &d : active_)
                for (const auto &a : d.list)
                    if (a.function == fn && shown_function(d, a.input) == fn) pending_.push_back({d.name, a.input, fn});
        }
        // az eszköz most jelent meg a buszon (bekapcsolt / újraindult / új címet kapott): azonnal mindent
        for (const auto &d : active_) {
            const std::uint8_t addr = resolve ? resolve(d.name) : 0xFF;
            auto it = dev_addr_.find(d.name);
            if ((it == dev_addr_.end() || it->second != addr) && addr < 0xFE) queue_device_labels(d);
            dev_addr_[d.name] = addr;
        }
        // lassú kör: minden hozzárendelés (a később bekapcsolt joystick is megkapja)
        if (round_due_ || now_ms - last_round_ms_ >= AUXL_REFRESH_MS) {
            round_due_ = false;
            last_round_ms_ = now_ms;
            for (const auto &d : active_) queue_device_labels(d);
        }
        if (pending_.size() > 64) pending_.erase(pending_.begin(), pending_.end() - 64);   // elakadt küldés
        // ciklusonként legfeljebb 4 keret, hogy a buszt ne terheljük
        while (!pending_.empty() && frames.size() < 4 * AUXL_FRAME_LEN) {
            const PendingLabel p = pending_.front();
            pending_.pop_front();
            if (!still_assigned(p)) continue;   // közben megváltozott a hozzárendelés: elavult sor
            const std::uint8_t addr = resolve ? resolve(p.name) : 0xFF;
            if (addr >= 0xFE) continue;   // az eszköz nincs a buszon
            auxl_label_t l{};
            l.input_addr = addr;
            l.input_obj = p.input;
            if (p.function == 0xFFFF) {
                l.msg = AUXL_MSG_CLEAR;
                l.state = AUXL_STATE_NONE;
            } else {
                l.msg = AUXL_MSG_LABEL;
                l.catalog = label_catalog(p.function, &l.flags);
                auto it = fn_state_.find(p.function);
                l.state = (l.flags & AUXL_FLAG_TOGGLE) && it != fn_state_.end() ? it->second : AUXL_STATE_NONE;
            }
            std::uint8_t f[AUXL_FRAME_LEN];
            auxl_encode(&l, f);
            frames.insert(frames.end(), f, f + AUXL_FRAME_LEN);
            ++taken;
        }
    }
    std::size_t sent = 0;
    for (std::size_t i = 0; i + AUXL_FRAME_LEN <= frames.size(); i += AUXL_FRAME_LEN) {
        if (!send || !send(&frames[i])) break;   // a többi a következő körben megy újra
        ++sent;
    }
    std::lock_guard<std::mutex> g(mx_);
    labels_sent_ += static_cast<unsigned>(sent);   // a ki nem ment keretek a következő lassú körben mennek újra
    (void)taken;
}

void AuxN::failed(unsigned reason) {
    std::lock_guard<std::mutex> g(mx_);
    ++failures_;
    last_failure_ = reason;
}

std::string AuxN::json() const {
    std::lock_guard<std::mutex> g(mx_);
    unsigned assigned = 0;
    for (const auto &d : devs_) assigned += static_cast<unsigned>(d.list.size());
    char b[256];
    std::snprintf(b, sizeof b,
                  "{\"functions\":%u,\"devices\":%u,\"assigned\":%u,\"events\":%u,\"actions\":%u,\"stores\":%u,"
                  "\"failures\":%u,\"last_failure\":%u,\"last_fn\":%u,\"last_value\":%d,\"labels_sent\":%u}",
                  static_cast<unsigned>(sizeof(vt::AUX_FUNCTIONS) / sizeof(vt::AUX_FUNCTIONS[0])),
                  static_cast<unsigned>(devs_.size()), assigned, events_, actions_, stores_, failures_, last_failure_,
                  static_cast<unsigned>(last_fn_), last_val_ == 0xFFFF ? -1 : static_cast<int>(last_val_), labels_sent_);
    return b;
}

} // namespace app
