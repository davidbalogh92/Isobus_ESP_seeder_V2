"""A virtuális munkagép próbája hardver nélkül: a teszt egy CANlinket és azon egy terminált játszik el.

Ellenőrzi, hogy a program csatlakozik, címet foglal a vetőgép NAME-jével, válaszol a címlekérdezésre, és a
terminál megjelenésekor elkezdi a VT kapcsolatot (Working Set Master, majd kérdés a terminálnak).

Használat: virtual_implement_test.py <virtual_seeder>
"""
import socket
import subprocess
import sys
import time

TIMEOUT_S = 30
VT_ADDRESS = 0x26
GET_BITRATE, SET_BITRATE, FRAME_29_BIT, FRAME_29_BIT_TIMESTAMP = 0x56, 0x57, 0x02, 0x03


def pdu(command, data):
    message = bytes((0x43, 1 + len(data), command)) + data
    checksum = 0
    for byte in message:
        checksum ^= byte
    return message + bytes((checksum, 0x0D))


def frame(identifier, data):
    return pdu(FRAME_29_BIT, identifier.to_bytes(4, "big") + data)


def isobus_name(identity, function, device_class):
    value = identity | function << 40 | device_class << 49 | 2 << 60 | 1 << 63   # mezőgazdasági, változtatható cím
    return value.to_bytes(8, "little")


class Bus:
    def __init__(self, connection):
        self.connection = connection
        self.connection.settimeout(0.2)
        self.buffer = b""

    def frames(self):
        """A beérkezett CAN keretek (azonosító, adat); a bitráta-parancsokra közben válaszol."""
        try:
            data = self.connection.recv(4096)
            if not data:
                raise SystemExit("[HIBA] a program bontotta a kapcsolatot")
            self.buffer += data
        except socket.timeout:
            pass
        while len(self.buffer) >= 2 and len(self.buffer) >= self.buffer[1] + 4:
            length = self.buffer[1] + 4
            message, self.buffer = self.buffer[:length], self.buffer[length:]
            if message[2] in (GET_BITRATE, SET_BITRATE):
                self.connection.sendall(pdu(message[2], b"\x04"))   # 250 kbit/s
            elif message[2] in (FRAME_29_BIT, FRAME_29_BIT_TIMESTAMP):
                end = -6 if message[2] == FRAME_29_BIT_TIMESTAMP else -2
                yield int.from_bytes(message[3:7], "big") & 0x1FFFFFFF, message[7:end]

    def wait_for(self, what, matches, every_second=lambda: None):
        end = time.monotonic() + TIMEOUT_S
        next_call = 0.0
        while time.monotonic() < end:
            if time.monotonic() >= next_call:
                every_second()
                next_call = time.monotonic() + 1.0
            for identifier, data in self.frames():
                if matches(identifier, data):
                    print("[ OK ]", what)
                    return identifier, data
        raise SystemExit("[HIBA] " + what)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    server = socket.create_server(("127.0.0.1", 0))
    server.settimeout(TIMEOUT_S)
    program = subprocess.Popen([sys.argv[1], "--interface", "127.0.0.1:%d" % server.getsockname()[1], "--speed", "8"])
    try:
        bus = Bus(server.accept()[0])

        def is_claim(identifier, _):
            return identifier >> 8 == 0x18EEFF

        identifier, name = bus.wait_for("címfoglalás", is_claim)
        address = identifier & 0xFF
        value = int.from_bytes(name, "little")
        if (value >> 49 & 0x7F, value >> 60 & 0x7) != (4, 2):
            raise SystemExit("[HIBA] a NAME nem vetőgépé: " + name.hex())
        print("[ OK ] a NAME vetőgépé")

        def terminal():
            bus.connection.sendall(
                frame(0x18EEFF00 | VT_ADDRESS, isobus_name(1, 29, 0))
                + frame(0x18FE0F00 | VT_ADDRESS, b"hu\x00\x00\x00\x00\xff\xff")
                + frame(0x1CE6FF00 | VT_ADDRESS, b"\xfe\xff\xff\xff\xff\xff\x00\xff")
            )

        bus.connection.sendall(frame(0x18EAFF00 | VT_ADDRESS, b"\x00\xee\x00"))
        bus.wait_for("válasz a címlekérdezésre", lambda i, d: is_claim(i, d) and i & 0xFF == address)
        bus.wait_for("Working Set Master", lambda i, _: i & 0x3FFFFFF == 0x0FE0D00 | address, terminal)
        bus.wait_for("kérdés a terminálnak", lambda i, _: i & 0x3FFFFFF == 0x0E70000 | VT_ADDRESS << 8 | address, terminal)
    finally:
        program.kill()
        program.wait()


if __name__ == "__main__":
    main()
