"""Monta uma entrada de otadata que seleciona a partição desejada.

Formato esp_ota_select_entry_t: ota_seq (u32), seq_label[20], ota_state (u32),
crc (u32). Neste firmware o CRC cobre apenas os 4 bytes de ota_seq, com
crc32_le(init=0xFFFFFFFF) e sem XOR final — conferido contra duas entradas
gravadas pelo próprio painel (seq=3 -> 0xed4a5011, seq=1 -> 0x4743989a).

O slot inicializado é o de maior seq; o índice da partição é seq % 2
(0 -> app0, 1 -> app1). O outro slot fica em 0xFF.
"""
import struct
import sys
import zlib

REGION = 0x2000
VALID = 0x00000002


def entry(seq):
    body = struct.pack("<I", seq) + b"\xff" * 20 + struct.pack("<I", VALID)
    crc = zlib.crc32(struct.pack("<I", seq), 0xFFFFFFFF)
    return body + struct.pack("<I", crc)


def main():
    if len(sys.argv) != 4:
        print("uso: otadata.py <slot 0|1> <seq> <saida.bin>")
        return 2
    slot = int(sys.argv[1])
    seq = int(sys.argv[2])
    if slot not in (0, 1):
        print("slot deve ser 0 ou 1")
        return 2
    # Neste painel o slot 0 seleciona app1 e o slot 1 seleciona app0
    # (conferido em bancada). O slot não usado fica em 0xFF.
    blob = bytearray(b"\xff" * REGION)
    blob[slot * 32:slot * 32 + 32] = entry(seq)
    with open(sys.argv[3], "wb") as handle:
        handle.write(blob)
    print(f"slot={slot} seq={seq} -> app{1 - slot}  crc=0x{struct.unpack('<I', blob[slot*32+28:slot*32+32])[0]:08x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
