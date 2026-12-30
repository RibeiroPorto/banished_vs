import struct
from pathlib import Path


def lzf_decompress(src: bytes, max_out: int = 0x8000) -> bytes:
    out = bytearray()
    i = 0
    n = len(src)
    while i < n:
        ctrl = src[i]
        i += 1
        if ctrl < 0x20:
            count = ctrl + 1
            if i + count > n or len(out) + count > max_out:
                raise ValueError("LZF literal bounds error")
            out.extend(src[i : i + count])
            i += count
        else:
            length = ctrl >> 5
            dist = ((ctrl & 0x1F) << 8) + 1
            if length == 7:
                length += src[i]
                i += 1
            dist += src[i]
            i += 1
            ref = len(out) - dist
            if ref < 0 or len(out) + length + 2 > max_out:
                raise ValueError(f"LZF match bounds error: ref={ref}, len={length+2}")
            for _ in range(length + 2):
                out.append(out[ref])
                ref += 1
    return bytes(out)


def decompress_stream(buf: bytes) -> bytes:
    (win_count,) = struct.unpack_from("<I", buf, 0)
    entries = []
    pos = 4
    for _ in range(win_count):
        off, csize, usize = struct.unpack_from("<IHH", buf, pos)
        pos += 8
        entries.append((off, csize, usize))
    out = bytearray()
    for off, csize, usize in entries:
        if csize != 0:
            chunk = lzf_decompress(buf[off : off + csize], max(usize, 0x8000))
            assert len(chunk) == usize, f"Expected {usize}, got {len(chunk)}"
            out.extend(chunk)
        else:
            out.extend(buf[off : off + usize])
    return bytes(out)


def read_pkg_dir(pkg_path: Path) -> tuple[bool, int, bytes]:
    with pkg_path.open("rb") as f:
        (word,) = struct.unpack("<I", f.read(4))
        flag = bool(word & 0x80000000)
        dir_off = word & 0x7FFFFFFF
        f.seek(dir_off)
        (dir_comp_size,) = struct.unpack("<I", f.read(4))
        dir_comp = f.read(dir_comp_size)
    return flag, dir_off, decompress_stream(dir_comp)


def main():
    windata = Path(r"D:\projects\bani\Banished\Win64\WinData")
    dumps = Path(r"D:\projects\bani\04_dumps")
    for name in ["patch0.pkg", "patch1.pkg", "data0.pkg", "data1.pkg"]:
        p = windata / name
        flag, dir_off, raw = read_pkg_dir(p)
        print(f"[{name}] flag={flag}, dir_off={hex(dir_off)}, decompressed_dir_len={len(raw)}")
        print("  HEX(0..96):", raw[:96].hex(" "))
        print("  ASC(0..128):", "".join(chr(b) if 32 <= b < 127 else "." for b in raw[:128]))
        (dumps / f"{p.stem}_dir.bin").write_bytes(raw)


if __name__ == "__main__":
    main()
