#pragma once
// A VT kliens kiegészítése: az AKTÍV AUX-N hozzárendelések kiolvasása a joystick címkékhez (aux_label_protocol.h).
// A könyvtár ezeket védett (protected) tagban, a saját zárja alatt tartja; itt ugyanazzal a zárral másoljuk.
// (A tárolt / preferált lista nem jó erre: az a terminál újraindulás utáni visszaállításához való, és megmarad
// akkor is, ha a gombot közben egy másik gép funkciójához rendelték.)
#include "aux_n.hpp"
#include "isobus/isobus/isobus_virtual_terminal_client.hpp"

#include <vector>

namespace app {

class AuxVtClient : public isobus::VirtualTerminalClient {
public:
    using isobus::VirtualTerminalClient::VirtualTerminalClient;

    /// A jelenleg Ready AUX bemeneti eszközök aktív hozzárendelései (szálbiztos másolat).
    std::vector<AuxDevice> active_aux_assignments() {
        std::vector<AuxDevice> out;
        LOCK_GUARD(isobus::Mutex, auxiliaryAssignmentMutex);
        for (const auto &d : assignedAuxiliaryInputDevices) {
            if (!d.ready) continue;
            AuxDevice a;
            a.name = d.name;
            a.model = d.modelIdentificationCode;
            for (const auto &f : d.functions)
                a.list.push_back({f.functionObjectID, f.inputObjectID, static_cast<std::uint8_t>(f.functionType)});
            out.push_back(a);
        }
        return out;
    }
};

}  // namespace app
