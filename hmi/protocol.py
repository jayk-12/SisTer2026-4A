"""Protokol paket: [0xAA][LEN][CMD][PAYLOAD][CRC8]. Identik dengan firmware/protocol.c."""
import struct, time

HDR, MAX_LEN, TIMEOUT_S = 0xAA, 32, 0.05
CMD_SET_SP, CMD_SET_PI, CMD_SET_MODE, CMD_SET_DUTY, CMD_HANG = 0x01, 0x02, 0x03, 0x04, 0x7F
TLM_DATA, TLM_ACK = 0x81, 0x82
STATES = ["IDLE", "AUTO", "MANUAL", "SENSOR_FAULT"]
TLM_FMT = "<IHHHHBBHHHH"          # tick, adc, sp, duty, lux, state, flags, ok, crc, len, tmo (22 byte)


def crc8(data: bytes) -> int:
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c


def build(cmd: int, payload: bytes = b"") -> bytes:
    body = bytes([1 + len(payload), cmd]) + payload
    return bytes([HDR]) + body + bytes([crc8(body)])


def set_sp(v):        return build(CMD_SET_SP, struct.pack("<H", v))
def set_pi(kp, ki):   return build(CMD_SET_PI, struct.pack("<ff", kp, ki))
def set_mode(manual): return build(CMD_SET_MODE, bytes([1 if manual else 0]))
def set_duty(v):      return build(CMD_SET_DUTY, struct.pack("<H", v))


class Parser:
    def __init__(self):
        self.st, self.buf, self.len, self.last = "HDR", bytearray(), 0, time.monotonic()
        self.ok = self.crc_err = self.len_err = self.timeout_err = 0

    def check_timeout(self):
        if self.st != "HDR" and time.monotonic() - self.last > TIMEOUT_S:
            self.st = "HDR"; self.timeout_err += 1

    def feed(self, b: int):
        """Kembalikan (cmd, payload) bila ada paket valid, selain itu None."""
        self.last = time.monotonic()
        if self.st == "HDR":
            if b == HDR: self.st = "LEN"
        elif self.st == "LEN":
            if 1 <= b <= MAX_LEN:
                self.len, self.buf, self.st = b, bytearray([b]), "BODY"
            else:
                self.len_err += 1
                self.st = "LEN" if b == HDR else "HDR"
        elif self.st == "BODY":
            self.buf.append(b)
            if len(self.buf) == self.len + 1: self.st = "CRC"
        elif self.st == "CRC":
            self.st = "HDR"
            if crc8(bytes(self.buf)) == b:
                self.ok += 1
                return self.buf[1], bytes(self.buf[2:])
            self.crc_err += 1
        return None
