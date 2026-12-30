import json
import os
import shutil
import stat
import struct
import xml.etree.ElementTree as ET
import zipfile
import hashlib
from pathlib import Path

ROOT = Path(r"C:\Users\lpriy\.gemini\antigravity\scratch\dxball-portmaster")
ORIG_DIR = ROOT / "_original" / "Dxball"
ART_DIR = ROOT / "artwork"
BIN_AARCH64 = ROOT / "build" / "aarch64" / "dxball.aarch64"
DIST = ROOT / "dist"
RELEASES = ROOT / "releases"

SKIP_ORIG_FILES = {"dxball.exe", "install.log"}
TEXT_EXTS = {".sh", ".env", ".json", ".xml", ".md", ".txt"}


def enforce_lf(path: Path):
    raw = path.read_bytes()
    fixed = raw.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    if fixed != raw:
        path.write_bytes(fixed)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def validate_elf(path: Path):
    d = path.read_bytes()
    assert d[:4] == b"\x7fELF" and d[4] == 2 and d[5] == 1, "Not ELF64 little-endian"
    e_type, e_machine = struct.unpack_from("<HH", d, 16)
    assert e_type == 3, f"Expected PIE (3), got {e_type}"
    assert e_machine == 183, f"Expected AArch64 (183), got {e_machine}"

    e_shoff = struct.unpack_from("<Q", d, 40)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", d, 58)
    sh_str_off, sh_str_sz = struct.unpack_from("<QQ", d, e_shoff + e_shstrndx * e_shentsize + 24)
    shstr = d[sh_str_off : sh_str_off + sh_str_sz]

    def get_str(tbl, off):
        e = tbl.find(b"\x00", off)
        return tbl[off:e].decode("ascii", "ignore")

    sections = {}
    for i in range(e_shnum):
        base = e_shoff + i * e_shentsize
        name_off, sh_type, sh_flags, sh_addr, sh_off, sh_size, sh_link, sh_info, sh_align, sh_entsize = (
            struct.unpack_from("<IIQQQQIIQQ", d, base)
        )
        sections[get_str(shstr, name_off)] = (sh_type, sh_flags, sh_addr, sh_off, sh_size, sh_link, sh_entsize)

    assert ".dxball_board" in sections, "Missing .dxball_board section"
    board_sz = sections[".dxball_board"][4]
    assert board_sz >= 20432, f".dxball_board too small: {board_sz}"

    interp_off, interp_sz = sections[".interp"][3], sections[".interp"][4]
    interp = d[interp_off : interp_off + interp_sz].rstrip(b"\x00").decode()
    assert interp == "/lib/ld-linux-aarch64.so.1", f"Unexpected interp: {interp}"

    dyn_off, dyn_sz, dyn_link = sections[".dynamic"][3], sections[".dynamic"][4], sections[".dynamic"][5]
    _, _, _, dstr_off, dstr_sz, _, _ = struct.unpack_from("<IIQQQQIIQQ", d, e_shoff + dyn_link * e_shentsize)[:7]
    dstr = d[dstr_off : dstr_off + dstr_sz]
    needed = []
    for off in range(dyn_off, dyn_off + dyn_sz, 16):
        tag, val = struct.unpack_from("<qQ", d, off)
        if tag == 0:
            break
        if tag == 1:
            needed.append(get_str(dstr, val))
    assert needed == ["libSDL2-2.0.so.0", "libm.so.6", "libc.so.6"], f"Unexpected DT_NEEDED: {needed}"

    # Verify zero C++ allocator interposition
    dsym_off, dsym_sz, _, dsym_ent = (
        sections[".dynsym"][3],
        sections[".dynsym"][4],
        sections[".dynsym"][5],
        sections[".dynsym"][6],
    )
    for off in range(dsym_off, dsym_off + dsym_sz, dsym_ent):
        st_name, _, _, st_shndx, _, _ = struct.unpack_from("<IBBHQQ", d, off)
        if st_name == 0 or st_shndx == 0:
            continue
        sname = get_str(dstr, st_name)
        assert not sname.startswith("_Zn") and not sname.startswith("_Zd") and not sname.startswith("dxball_"), (
            f"Leaked dynamic symbol: {sname}"
        )

    glibc_vers = set()
    idx = 0
    while True:
        i = dstr.find(b"GLIBC_", idx)
        if i == -1:
            break
        glibc_vers.add(get_str(dstr, i))
        idx = i + 1
    assert glibc_vers == {"GLIBC_2.17"}, f"Unexpected GLIBC versions: {glibc_vers}"
    print(f"ELF VALID: {path.name} ({len(d)} bytes, AArch64 PIE, .dxball_board={board_sz}B, GLIBC=2.17, NEEDED={needed})")


def add_file_to_zip(zf: zipfile.ZipFile, src: Path, arcname: str, executable: bool):
    zi = zipfile.ZipInfo(arcname)
    zi.compress_type = zipfile.ZIP_DEFLATED
    zi.create_system = 3  # Unix
    mode = 0o100755 if executable else 0o100644
    zi.external_attr = (mode & 0xFFFF) << 16
    zf.writestr(zi, src.read_bytes())


def build_zip(zip_path: Path, base_dir: Path, include_gamedata: bool):
    if zip_path.exists():
        zip_path.unlink()
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for p in sorted(base_dir.rglob("*")):
            if p.is_dir():
                continue
            rel = p.relative_to(base_dir).as_posix()
            if not include_gamedata and rel.startswith("dxball/gamedata/"):
                continue
            if not include_gamedata and rel == "dxball/port.json":
                pj = json.loads(p.read_text(encoding="utf-8"))
                pj["attr"]["rtr"] = False
                pj["attr"]["inst"] = (
                    "Copy the original DX-Ball v1.07 game files (intro.pcx, default.bds, *.pcx, *.sbk, *.wav, *.mds) "
                    "into ports/dxball/gamedata/ and launch DX-Ball."
                )
                zi = zipfile.ZipInfo(rel)
                zi.compress_type = zipfile.ZIP_DEFLATED
                zi.create_system = 3
                zi.external_attr = (0o100644 & 0xFFFF) << 16
                zf.writestr(zi, (json.dumps(pj, indent=2) + "\n").encode("utf-8"))
                continue
            is_exec = rel.endswith(".sh") or rel.endswith(".aarch64")
            add_file_to_zip(zf, p, rel, executable=is_exec)
        if not include_gamedata:
            placeholder = (
                "Copy the DX-Ball v1.07 files (default.bds, *.pcx, *.sbk, *.wav, *.mds)\n"
                "from your DX-Ball installation into this folder.\n"
                "Uppercase Windows filenames are automatically normalized on launch.\n"
            )
            zi = zipfile.ZipInfo("dxball/gamedata/PLACE_DXBALL_107_FILES_HERE.txt")
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.create_system = 3
            zi.external_attr = (0o100644 & 0xFFFF) << 16
            zf.writestr(zi, placeholder.encode("utf-8"))

    # Verify zip integrity & Unix executable permissions
    with zipfile.ZipFile(zip_path, "r") as zf:
        bad = zf.testzip()
        assert bad is None, f"Corrupt zip entry: {bad}"
        names = set(zf.namelist())
        assert "DX-Ball.sh" in names and "dxball/dxball.aarch64" in names
        for req_exec in ("DX-Ball.sh", "dxball/dxball.aarch64"):
            info = zf.getinfo(req_exec)
            mode = (info.external_attr >> 16) & 0o777
            assert mode == 0o755, f"{req_exec} mode in {zip_path.name} is {oct(mode)}, expected 0o755"
        for info in zf.infolist():
            if info.filename.startswith("dxball/gamedata/") and info.filename.endswith("readme.txt"):
                continue
            if Path(info.filename).suffix.lower() in TEXT_EXTS:
                raw = zf.read(info.filename)
                assert b"\r" not in raw, f"CR byte found in {zip_path.name}:{info.filename}"
    print(f"ZIP VALID: {zip_path.name} ({zip_path.stat().st_size} bytes, {len(names)} files, sha256={sha256_file(zip_path)[:16]}...)")


def main():
    assert BIN_AARCH64.exists(), f"Missing ARM64 binary: {BIN_AARCH64}"
    validate_elf(BIN_AARCH64)

    # Populate dist/
    (DIST / "dxball" / "gamedata").mkdir(parents=True, exist_ok=True)
    (DIST / "Imgs").mkdir(parents=True, exist_ok=True)

    shutil.copy2(BIN_AARCH64, DIST / "dxball" / "dxball.aarch64")
    shutil.copy2(ART_DIR / "cover.png", DIST / "dxball" / "cover.png")
    shutil.copy2(ART_DIR / "screenshot.png", DIST / "dxball" / "screenshot.png")
    shutil.copy2(ART_DIR / "cover.png", DIST / "Imgs" / "DX-Ball.png")

    # Copy all original DX-Ball v1.07 assets in clean lowercase
    copied = 0
    for src in sorted(ORIG_DIR.iterdir()):
        if not src.is_file():
            continue
        low = src.name.lower()
        if low in SKIP_ORIG_FILES:
            continue
        dst = DIST / "dxball" / "gamedata" / low
        shutil.copy2(src, dst)
        copied += 1
    print(f"Populated dist/dxball/gamedata/ with {copied} lowercase game files.")

    # Normalize line endings on all text files in dist/ (skip original readme.txt)
    for p in DIST.rglob("*"):
        if p.is_file() and p.suffix.lower() in {".sh", ".env", ".json", ".xml", ".md"}:
            enforce_lf(p)
            assert b"\r" not in p.read_bytes(), f"CR remaining in {p}"

    # Validate port.json and gameinfo.xml syntax
    json.loads((DIST / "dxball" / "port.json").read_text(encoding="utf-8"))
    ET.parse(DIST / "dxball" / "gameinfo.xml")
    print("Validated LF line endings, port.json, and gameinfo.xml.")

    RELEASES.mkdir(parents=True, exist_ok=True)
    build_zip(RELEASES / "dxball-portmaster-ready.zip", DIST, include_gamedata=True)
    build_zip(RELEASES / "dxball-portmaster-byof.zip", DIST, include_gamedata=False)
    print(f"ARM64 binary SHA-256: {sha256_file(DIST / 'dxball' / 'dxball.aarch64')}")


if __name__ == "__main__":
    main()
