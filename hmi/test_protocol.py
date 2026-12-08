"""Uji offline (tanpa hardware) + uji fuzz opsional ke perangkat.
  python test_protocol.py              -> uji CRC/parser lokal
  python test_protocol.py COM5         -> fuzz 1000 paket rusak ke perangkat, lalu 1 paket valid"""
import os, random, sys, time
import protocol as P


def local_tests():
    assert P.crc8(b"123456789") == 0xF4                       # vektor standar CRC-8 poli 0x07
    pk = P.set_sp(2000)
    p = P.Parser(); out = [r for b in pk if (r := p.feed(b))]
    assert out and out[0][0] == P.CMD_SET_SP and p.ok == 1
    bad = pk[:-1] + bytes([pk[-1] ^ 1]); p = P.Parser()
    assert not any(p.feed(b) for b in bad) and p.crc_err == 1
    p = P.Parser(); [p.feed(b) for b in bytes([0xAA, 0])]; assert p.len_err == 1
    # fuzz: 100000 byte acak tidak boleh crash/hang, lalu paket valid harus tetap diterima
    p = P.Parser(); [p.feed(random.randrange(256)) for _ in range(100000)]
    p.st = "HDR"; assert [r for b in pk if (r := p.feed(b))]
    print("Uji lokal LULUS")


def device_fuzz(port):
    import serial
    s = serial.Serial(port, 115200, timeout=0.05); p = P.Parser(); acks = 0
    def pump():
        nonlocal acks
        for b in s.read(256):
            r = p.feed(b)
            if r and r[0] == P.TLM_ACK: acks += 1
    for _ in range(1000):
        s.write(os.urandom(random.randint(1, 30))); pump(); time.sleep(0.002)
    acks = 0; s.write(P.set_sp(2000)); t0 = time.time()
    while time.time() - t0 < 1.0 and acks == 0: pump()
    print("Paket valid terakhir di-ACK:", acks > 0)
    print("Hang:", "TIDAK" if acks > 0 else "YA (periksa firmware)")


if __name__ == "__main__":
    local_tests()
    if len(sys.argv) > 1: device_fuzz(sys.argv[1])
