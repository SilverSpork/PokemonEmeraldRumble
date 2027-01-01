#!/usr/bin/env python3
import hashlib
import os
import struct
import sys

EOF_OFFSET = 0x454F46  # "EOF" in ASCII - forbidden as an IPS record offset


def fix_gba_header(rom: bytearray, game_code: bytes) -> bytearray:
    assert len(game_code) == 4
    out = bytearray(rom)
    out[0xAC:0xB0] = game_code
    chk = 0
    for b in out[0xA0:0xBD]:
        chk = (chk - b) & 0xFF
    chk = (chk - 0x19) & 0xFF
    out[0xBD] = chk
    return out


def create_ips(base: bytes, target: bytes) -> bytes:
    if len(target) > 0x1000000:
        raise ValueError(f"Target ROM too large for IPS: {len(target)} bytes (max 16MB)")
    max_len = max(len(base), len(target))
    if len(target) < len(base):
        raise ValueError("Target ROM smaller than base ROM")

    # Find diff intervals [start, end)
    hunks = []
    i = 0
    n = len(target)
    base_len = len(base)
    while i < n:
        b_byte = base[i] if i < base_len else None
        if b_byte != target[i]:
            start = i
            i += 1
            while i < n:
                b2 = base[i] if i < base_len else None
                if b2 != target[i]:
                    i += 1
                else:
                    # Merge gaps <= 6 bytes
                    gap = 0
                    while i + gap < n and gap <= 6:
                        bg = base[i + gap] if (i + gap) < base_len else None
                        if bg != target[i + gap]:
                            break
                        gap += 1
                    if gap <= 6 and i + gap < n:
                        i += gap
                    else:
                        break
            hunks.append((start, i))
        else:
            i += 1

    out = bytearray(b"PATCH")
    for start, end in hunks:
        pos = start
        while pos < end:
            if pos == EOF_OFFSET:
                pos -= 1
            # Check for long RLE run of identical bytes (saves space on padding)
            run_byte = target[pos]
            run_end = pos + 1
            while run_end < end and target[run_end] == run_byte and (run_end - pos) < 0xFFFF:
                run_end += 1
            if (run_end - pos) >= 16:
                count = run_end - pos
                out.extend(pos.to_bytes(3, "big"))
                out.extend(b"\x00\x00")
                out.extend(struct.pack(">H", count))
                out.append(run_byte)
                pos = run_end
            else:
                chunk_end = min(end, pos + 0xFFFF)
                # Stop before a long RLE run if one starts inside this chunk
                data = target[pos:chunk_end]
                out.extend(pos.to_bytes(3, "big"))
                out.extend(struct.pack(">H", len(data)))
                out.extend(data)
                pos = chunk_end

    out.extend(b"EOF")
    return bytes(out)


def apply_ips(base: bytes, patch: bytes) -> bytes:
    assert patch[:5] == b"PATCH", "Invalid IPS header"
    out = bytearray(base)
    idx = 5
    while idx < len(patch):
        if patch[idx:idx + 3] == b"EOF":
            break
        offset = int.from_bytes(patch[idx:idx + 3], "big")
        idx += 3
        size = struct.unpack(">H", patch[idx:idx + 2])[0]
        idx += 2
        if size == 0:
            rle_size = struct.unpack(">H", patch[idx:idx + 2])[0]
            idx += 2
            val = patch[idx]
            idx += 1
            if offset + rle_size > len(out):
                out.extend(b"\x00" * (offset + rle_size - len(out)))
            out[offset:offset + rle_size] = bytes([val]) * rle_size
        else:
            data = patch[idx:idx + size]
            idx += size
            if offset + size > len(out):
                out.extend(b"\x00" * (offset + size - len(out)))
            out[offset:offset + size] = data
    return bytes(out)


def main():
    if len(sys.argv) not in (4, 5):
        print("Usage: make_ips.py <clean_rom.gba> <built_rom.gba> <out_dir> [version]")
        sys.exit(1)

    clean_path, built_path, out_dir = sys.argv[1:4]
    ver = sys.argv[4] if len(sys.argv) == 5 else "v2"
    os.makedirs(out_dir, exist_ok=True)

    with open(clean_path, "rb") as f:
        clean_rom = f.read()
    with open(built_path, "rb") as f:
        built_rom = f.read()

    print(f"Clean ROM: {len(clean_rom)} bytes, SHA1={hashlib.sha1(clean_rom).hexdigest()}")
    print(f"Built ROM: {len(built_rom)} bytes, SHA1={hashlib.sha1(built_rom).hexdigest()}")
    print(f"Built GameCode: {built_rom[0xAC:0xB0]!r}, Checksum: 0x{built_rom[0xBD]:02X}")

    # Pad built ROM to exact 16MB if slightly smaller, or verify <= 16MB
    if len(built_rom) > 0x1000000:
        raise RuntimeError(f"Built ROM exceeds 16MB ({len(built_rom)} bytes)!")
    if len(built_rom) < len(clean_rom):
        built_rom = built_rom + b"\xFF" * (len(clean_rom) - len(built_rom))

    # 1. Standard BPEE ROM + IPS
    bpee_rom = bytes(fix_gba_header(bytearray(built_rom), b"BPEE"))
    bpee_ips = create_ips(clean_rom, bpee_rom)
    assert apply_ips(clean_rom, bpee_ips) == bpee_rom, "BPEE IPS verification failed!"
    bpee_ips_path = os.path.join(out_dir, f"pokeemerald_rumble_{ver}_standard_BPEE.ips")
    with open(bpee_ips_path, "wb") as f:
        f.write(bpee_ips)
    print(f"Wrote {bpee_ips_path} ({len(bpee_ips)} bytes) - VERIFIED OK")

    # 2. Analogue Pocket openFPGA-GBA V49E (Drill Dozer header hackfix) ROM + IPS
    v49e_rom = bytes(fix_gba_header(bytearray(built_rom), b"V49E"))
    v49e_ips = create_ips(clean_rom, v49e_rom)
    assert apply_ips(clean_rom, v49e_ips) == v49e_rom, "V49E IPS verification failed!"
    v49e_ips_path = os.path.join(out_dir, f"pokeemerald_rumble_{ver}_openFPGA_V49E.ips")
    with open(v49e_ips_path, "wb") as f:
        f.write(v49e_ips)
    print(f"Wrote {v49e_ips_path} ({len(v49e_ips)} bytes) - VERIFIED OK")

    # Also save patched ROMs directly in out_dir for convenience
    with open(os.path.join(out_dir, f"pokeemerald_rumble_{ver}_openFPGA_V49E.gba"), "wb") as f:
        f.write(v49e_rom)
    with open(os.path.join(out_dir, f"pokeemerald_rumble_{ver}_standard_BPEE.gba"), "wb") as f:
        f.write(bpee_rom)
    print("Saved verified patched .gba ROMs as well!")


if __name__ == "__main__":
    main()
