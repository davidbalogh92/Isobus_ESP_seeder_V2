// AgIsoStack++ LockFreeQueue: több író szál egyszerre (a CAN küldősor így használja).
//
// A CANHardwareInterface a küldendő kereteket LockFreeQueue-ba teszi, amibe több szál ír: a CAN
// frissítő szála (ETP adatcsomagok), a VT kliens saját szála (Working Set Maintenance) és minden
// send_can_message-et hívó hely. Az eredeti push csak egy író szálra biztonságos – két egyidejű push
// ugyanarra a helyre írt, és egy keret elveszett (a VT „bad sequence number” miatt bontotta a pool
// feltöltését). A javítás (tools/agisostack_patch.py, host/CMakeLists.txt) zárat tesz a push köré.
//
// Ez a teszt több szálról nagy számú elemet tesz a sorba (a sor jóval kisebb az összesnél), egy
// olvasó folyamatosan veszi ki, és ellenőrzi, hogy minden elem pontosan egyszer érkezik meg.
#include "isobus/utility/thread_synchronization.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

namespace {
constexpr int WRITERS = 4;
constexpr std::uint32_t PER_WRITER = 200000;
constexpr std::size_t QUEUE_SIZE = 64;

struct Item {
    std::uint32_t writer = 0;
    std::uint32_t seq = 0;
};

/// egy kör: true, ha minden elem pontosan egyszer jött meg
bool run_round(int round, std::uint64_t &lost, std::uint64_t &dup) {
    LockFreeQueue<Item> q(QUEUE_SIZE);
    std::vector<std::vector<std::uint8_t>> seen(WRITERS, std::vector<std::uint8_t>(PER_WRITER, 0));
    std::atomic<int> writers_done{0};
    std::atomic<bool> go{false};

    std::thread reader([&] {
        Item it;
        auto idle_since = std::chrono::steady_clock::now();
        for (;;) {
            if (q.peek(it)) {
                q.pop();
                if (it.writer < WRITERS && it.seq < PER_WRITER) {
                    if (seen[it.writer][it.seq] < 255) ++seen[it.writer][it.seq];
                } else {
                    ++dup;   // értelmetlen (félbe írt) elem
                }
                idle_since = std::chrono::steady_clock::now();
            } else if (writers_done.load() == WRITERS &&
                       std::chrono::steady_clock::now() - idle_since > std::chrono::milliseconds(200)) {
                break;   // az írók végeztek, és a sor már egy ideje üres
            } else {
                std::this_thread::yield();
            }
        }
    });

    std::vector<std::thread> writers;
    for (int w = 0; w < WRITERS; ++w) {
        writers.emplace_back([&, w] {
            while (!go.load()) std::this_thread::yield();
            for (std::uint32_t i = 0; i < PER_WRITER; ++i) {
                const Item it{static_cast<std::uint32_t>(w), i};
                while (!q.push(it)) std::this_thread::yield();   // tele: újra (ahogy a CAN réteg is próbálja)
            }
            writers_done.fetch_add(1);
        });
    }
    go = true;
    for (auto &t : writers) t.join();
    reader.join();

    for (int w = 0; w < WRITERS; ++w)
        for (std::uint32_t i = 0; i < PER_WRITER; ++i) {
            if (seen[w][i] == 0) ++lost;
            else if (seen[w][i] > 1) dup += seen[w][i] - 1u;
        }
    std::printf("  %d. kör: elveszett %llu, többször érkezett %llu\n", round, static_cast<unsigned long long>(lost),
                static_cast<unsigned long long>(dup));
    return lost == 0 && dup == 0;
}
} // namespace

int main() {
    std::printf("LockFreeQueue: %d író szál × %u elem, sorméret %zu\n", WRITERS, PER_WRITER, QUEUE_SIZE);
    bool ok = true;
    for (int r = 1; r <= 5; ++r) {
        std::uint64_t lost = 0, dup = 0;
        ok = run_round(r, lost, dup) && ok;
    }
    std::printf(ok ? "RENDBEN: minden elem pontosan egyszer érkezett meg\n"
                   : "HIBA: elveszett vagy kétszer érkezett elem – a sor nem biztonságos több író szálra\n");
    return ok ? 0 : 1;
}
