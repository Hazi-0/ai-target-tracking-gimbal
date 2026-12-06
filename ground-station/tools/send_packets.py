"""PC -> STM32 sahte hedef paketi gonderici (Adim 4).

Kullanim:  python send_packets.py COM5
Gereken:   pip install pyserial

Hedefi ekranda daire cizer gibi hareket ettirir, 10 hz gonderir.
Her 10. pakette CRC bilerek bozulur: STM32 bunu reddetmeli.
STM32'nin ayni porttan geri yazdiklarini da "STM32>" diye ekrana basar
(ST-Link portuyla test ederken ayrica terminal acmaya gerek yok).
"""
import math
import struct
import sys
import time

import serial


def crc16_ccitt_false(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def build_packet(x: int, y: int, conf: int, seq: int) -> bytes:
    body = struct.pack("<BBHHBB", 0x01, 6, x, y, conf, seq)
    return b"\xAA\x55" + body + struct.pack("<H", crc16_ccitt_false(body))


def main() -> None:
    if len(sys.argv) < 2:
        print("Kullanim: python send_packets.py <PORT>   (ornek: COM5)")
        sys.exit(1)
    with serial.Serial(sys.argv[1], 115200, timeout=0) as port:
        seq = 0
        t0 = time.time()
        while True:
            t = time.time() - t0
            x = int(500 + 300 * math.cos(t))
            y = int(500 + 300 * math.sin(t))
            pkt = bytearray(build_packet(x, y, 90, seq))
            bad = seq % 10 == 9
            if bad:
                pkt[-1] ^= 0xFF          # CRC'yi boz
            port.write(pkt)
            print(f"PC>    seq={seq:3d} x={x:4d} y={y:4d} {'(BOZUK CRC)' if bad else ''}")
            waiting = port.in_waiting
            if waiting:
                for line in port.read(waiting).decode(errors="replace").splitlines():
                    if line.strip():
                        print("STM32> " + line.strip())
            seq = (seq + 1) & 0xFF
            time.sleep(0.1)


if __name__ == "__main__":
    main()
