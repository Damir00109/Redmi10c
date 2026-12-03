#!/usr/bin/env python3
"""
qti-chromatix-parser: Parse Qualcomm QTI Chromatix Parameter Parser V2.0.0
sensor module binaries (com.qti.sensormodule.*.bin).

Zero external dependencies (Python 3.8+ standard library only).
"""

import argparse
import hashlib
import http.server
import json
import os
import struct
import sys
import webbrowser
from dataclasses import dataclass, field, asdict
from pathlib import Path
from typing import Dict, List, Optional, Tuple


HEADER_MAGIC = b"QTI Chromatix Header"
SYM_ENTRY_SIZE = 72
REG_SETTING_SIZE = 80

MIPI_DT_NAMES = {
    0x2A: "RAW8",
    0x2B: "RAW10",
    0x2C: "RAW12",
    0x2D: "RAW14",
    0x1E: "YUV422_8",
    0x1F: "YUV422_10",
}


@dataclass
class SymbolEntry:
    sym_id: int
    name: str
    flags: int
    kind: int
    data_offset: int
    data_size: int


@dataclass
class RegSetting:
    addr: int
    val: int
    addr_type: int
    data_type: int
    op: int
    delay_us: int


@dataclass
class ResolutionMode:
    index: int
    width: int
    height: int
    bit_width: int
    mipi_dt: int
    mipi_dt_name: str
    vc: int
    fps: float
    lane_count: int
    pixel_clock_hz: int
    line_length_pclk: int
    frame_length_lines: int
    h_offset: int
    v_offset: int
    reg_settings: List[RegSetting] = field(default_factory=list)


@dataclass
class ParsedSensorModule:
    filename: str
    file_size: int
    header_size: int
    parser_version: str
    sha256_valid: Optional[bool]
    symbol_count: int
    sensor_name: str = ""
    eeprom_name: str = ""
    lane_assign: Optional[int] = None
    slave_addr_8bit: Optional[int] = None
    modes: List[ResolutionMode] = field(default_factory=list)
    init_settings: List[RegSetting] = field(default_factory=list)
    symbols: List[SymbolEntry] = field(default_factory=list)


def _u32(buf: bytes, off: int) -> int:
    return struct.unpack_from("<I", buf, off)[0] if off + 4 <= len(buf) else 0


def _u64(buf: bytes, off: int) -> int:
    return struct.unpack_from("<Q", buf, off)[0] if off + 8 <= len(buf) else 0


def _f64(buf: bytes, off: int) -> float:
    return struct.unpack_from("<d", buf, off)[0] if off + 8 <= len(buf) else 0.0


def _read_reg_array(
    blob: bytes, syms_by_id: Dict[int, SymbolEntry], reg_sym_id: int, count: int
) -> List[RegSetting]:
    sym = syms_by_id.get(reg_sym_id)
    if not sym:
        return []
    out: List[RegSetting] = []
    max_cnt = min(count, sym.data_size // REG_SETTING_SIZE)
    for i in range(max_cnt):
        e = sym.data_offset + i * REG_SETTING_SIZE
        if e + REG_SETTING_SIZE > len(blob):
            break
        reg_addr = _u64(blob, e + 0x10)
        d_cnt = _u64(blob, e + 0x18)
        d_sid = _u64(blob, e + 0x20)
        atype = _u64(blob, e + 0x28)
        dtype = _u64(blob, e + 0x30)
        op = _u64(blob, e + 0x38)
        del_cnt = _u64(blob, e + 0x40)
        del_sid = _u64(blob, e + 0x48)

        val = 0
        if d_cnt and d_sid in syms_by_id:
            ds = syms_by_id[d_sid]
            val = _u64(blob, ds.data_offset)
        delay_us = 0
        if del_cnt and del_sid in syms_by_id:
            ls = syms_by_id[del_sid]
            delay_us = _u64(blob, ls.data_offset)

        out.append(
            RegSetting(
                addr=reg_addr,
                val=val,
                addr_type=atype,
                data_type=dtype,
                op=op,
                delay_us=delay_us,
            )
        )
    return out


def parse_chromatix(raw: bytes, filename: str = "<memory>") -> ParsedSensorModule:
    if raw[: len(HEADER_MAGIC)] != HEADER_MAGIC:
        raise ValueError(f"Not a QTI Chromatix binary (magic={raw[:20]!r})")

    header_size = _u32(raw, 0x1C)
    parser_ver = raw[0x28:0x68].split(b"\x00", 1)[0].decode("ascii", "replace")
    sec_off = _u32(raw, 0x98)
    nsec = _u32(raw, 0x9C)

    secs: Dict[int, Tuple[int, int]] = {}
    for i in range(nsec):
        sid, off, sz = struct.unpack_from("<QQQ", raw, sec_off + i * 24)
        secs[sid] = (off, sz)

    if 0 not in secs or 1 not in secs:
        raise ValueError("Missing symbol (0) or data (1) section")

    s0_off, s0_sz = secs[0]
    s1_off, s1_sz = secs[1]

    sha256_valid: Optional[bool] = None
    if 2 in secs and len(raw) >= secs[2][0] + 32:
        s2_off, s2_sz = secs[2]
        if s2_sz == 32:
            expected = raw[s2_off : s2_off + 32]
            actual = hashlib.sha256(raw[:s2_off]).digest()
            sha256_valid = actual == expected

    blob = raw[s1_off : s1_off + s1_sz]
    syms: List[SymbolEntry] = []
    syms_by_id: Dict[int, SymbolEntry] = {}
    syms_by_name: Dict[str, List[SymbolEntry]] = {}

    nsyms = s0_sz // SYM_ENTRY_SIZE
    for i in range(nsyms):
        base = s0_off + i * SYM_ENTRY_SIZE
        if base + SYM_ENTRY_SIZE > len(raw):
            break
        sid = _u64(raw, base)
        name = raw[base + 8 : base + 40].split(b"\x00", 1)[0].decode("ascii", "replace")
        f1, f2, doff, dsz = struct.unpack_from("<QQQQ", raw, base + 40)
        entry = SymbolEntry(sid, name, f1, f2, doff, dsz)
        syms.append(entry)
        syms_by_id[sid] = entry
        syms_by_name.setdefault(name, []).append(entry)

    res = ParsedSensorModule(
        filename=filename,
        file_size=len(raw),
        header_size=header_size,
        parser_version=parser_ver,
        sha256_valid=sha256_valid,
        symbol_count=len(syms),
        symbols=syms,
    )

    if "sensorName" in syms_by_name:
        s = syms_by_name["sensorName"][0]
        res.sensor_name = (
            blob[s.data_offset : s.data_offset + s.data_size]
            .split(b"\x00", 1)[0]
            .decode("ascii", "replace")
        )

    if "EEPROMName" in syms_by_name:
        s = syms_by_name["EEPROMName"][0]
        res.eeprom_name = (
            blob[s.data_offset : s.data_offset + s.data_size]
            .split(b"\x00", 1)[0]
            .decode("ascii", "replace")
        )

    if "laneAssign" in syms_by_name:
        s = syms_by_name["laneAssign"][0]
        res.lane_assign = _u64(blob, s.data_offset)

    # Parse resolutionData modes (each mode struct is 0x120 bytes)
    if "resolutionData" in syms_by_name:
        rs = syms_by_name["resolutionData"][0]
        mode_stride = 0x120
        nmodes = max(1, rs.data_size // mode_stride)
        for m in range(nmodes):
            moff = rs.data_offset + m * mode_stride
            if moff + mode_stride > len(blob):
                break
            sc_cnt = _u64(blob, moff + 0x08)
            sc_sid = _u64(blob, moff + 0x10)
            line_len = _u64(blob, moff + 0x18)
            frame_len = _u64(blob, moff + 0x20)
            h_off = _u64(blob, moff + 0x28)
            v_off = _u64(blob, moff + 0x30)
            pclk = _u64(blob, moff + 0x38)
            fps = _f64(blob, moff + 0x50)
            lanes = _u64(blob, moff + 0x58)
            reg_cnt = _u64(blob, moff + 0x90)
            reg_sid = _u64(blob, moff + 0x98)

            vc = dt = width = height = bit_width = 0
            if sc_cnt and sc_sid in syms_by_id:
                sc = syms_by_id[sc_sid]
                vc = _u64(blob, sc.data_offset + 0x00)
                dt = _u64(blob, sc.data_offset + 0x08)
                width = _u64(blob, sc.data_offset + 0x20)
                height = _u64(blob, sc.data_offset + 0x28)
                bit_width = _u64(blob, sc.data_offset + 0x30)

            regs = _read_reg_array(blob, syms_by_id, reg_sid, reg_cnt)
            res.modes.append(
                ResolutionMode(
                    index=m,
                    width=width,
                    height=height,
                    bit_width=bit_width,
                    mipi_dt=dt,
                    mipi_dt_name=MIPI_DT_NAMES.get(dt, f"0x{dt:02x}"),
                    vc=vc,
                    fps=round(fps, 2),
                    lane_count=lanes,
                    pixel_clock_hz=pclk,
                    line_length_pclk=line_len,
                    frame_length_lines=frame_len,
                    h_offset=h_off,
                    v_offset=v_off,
                    reg_settings=regs,
                )
            )

    # Parse initSettings (24 bytes: sensorVersion, regCount, regSymId)
    if "initSettings" in syms_by_name:
        isym = syms_by_name["initSettings"][0]
        rcnt = _u64(blob, isym.data_offset + 0x08)
        rsid = _u64(blob, isym.data_offset + 0x10)
        res.init_settings = _read_reg_array(blob, syms_by_id, rsid, rcnt)

    return res


def format_c_header(mod: ParsedSensorModule) -> str:
    prefix = "".join(c if c.isalnum() else "_" for c in (mod.sensor_name or "sensor")).lower()
    lines = [
        f"/* Auto-generated by qti-chromatix-parser from {mod.filename} */",
        "#pragma once",
        "#include <linux/types.h>",
        "",
        "struct chromatix_reg {",
        "\tu16 addr;",
        "\tu16 val;",
        "\tu8 addr_bytes;",
        "\tu8 data_bytes;",
        "\tu32 delay_us;",
        "};",
        "",
        f"/* Sensor: {mod.sensor_name} | EEPROM: {mod.eeprom_name} | "
        f"lane_assign: {f'0x{mod.lane_assign:04x}' if mod.lane_assign is not None else 'n/a'} */",
        "",
    ]

    def emit_table(name: str, regs: List[RegSetting]):
        lines.append(f"static const struct chromatix_reg {prefix}_{name}[] = {{")
        for r in regs:
            lines.append(
                f"\t{{ 0x{r.addr:04x}, 0x{r.val:04x}, {r.addr_type}, {r.data_type}, {r.delay_us} }},"
            )
        lines.append("};")
        lines.append("")

    if mod.init_settings:
        emit_table("init_regs", mod.init_settings)
    for m in mod.modes:
        lines.append(
            f"/* Mode {m.index}: {m.width}x{m.height} @ {m.fps} fps, "
            f"{m.mipi_dt_name} (DT=0x{m.mipi_dt:02x}), {m.lane_count} lanes, "
            f"pclk={m.pixel_clock_hz} Hz, line={m.line_length_pclk}, frame={m.frame_length_lines} */"
        )
        emit_table(f"mode{m.index}_{m.width}x{m.height}_regs", m.reg_settings)

    return "\n".join(lines)


def print_summary(mod: ParsedSensorModule):
    print(f"File          : {mod.filename} ({mod.file_size} bytes, header={mod.header_size})")
    print(f"Parser        : {mod.parser_version}")
    print(f"SHA-256       : {mod.sha256_valid}")
    print(f"Symbols       : {mod.symbol_count}")
    print(f"Sensor Name   : {mod.sensor_name}")
    print(f"EEPROM Name   : {mod.eeprom_name}")
    if mod.lane_assign is not None:
        print(f"Lane Assign   : 0x{mod.lane_assign:04x}")
    print(f"Init Regs     : {len(mod.init_settings)}")
    print(f"Modes         : {len(mod.modes)}")
    for m in mod.modes:
        print(
            f"  Mode {m.index}: {m.width}x{m.height} {m.mipi_dt_name} (DT=0x{m.mipi_dt:02x}) "
            f"@ {m.fps} fps | {m.lane_count} lanes | pclk={m.pixel_clock_hz/1e6:.2f} MHz "
            f"| line={m.line_length_pclk} frame={m.frame_length_lines} | {len(m.reg_settings)} regs"
        )


def launch_gui(port: int = 8765):
    here = Path(__file__).resolve().parent
    os.chdir(here)
    handler = http.server.SimpleHTTPRequestHandler
    httpd = http.server.HTTPServer(("127.0.0.1", port), handler)
    url = f"http://127.0.0.1:{port}/index.html"
    print(f"Serving QTI Chromatix Parser GUI at {url} (Ctrl+C to stop)")
    webbrowser.open(url)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass


def main():
    ap = argparse.ArgumentParser(description="Parse Qualcomm QTI Chromatix Parameter Parser V2.0.0 .bin files")
    ap.add_argument("file", nargs="?", help="Path to com.qti.sensormodule.*.bin")
    ap.add_argument("--json", metavar="OUT", help="Export parsed data as JSON")
    ap.add_argument("--c-header", metavar="OUT", help="Export Linux V4L2 C header (.h)")
    ap.add_argument("--gui", action="store_true", help="Launch local drag-and-drop Web GUI")
    ap.add_argument("--port", type=int, default=8765, help="Port for --gui (default 8765)")
    args = ap.parse_args()

    if args.gui:
        launch_gui(args.port)
        return

    if not args.file:
        ap.print_help()
        sys.exit(1)

    p = Path(args.file)
    mod = parse_chromatix(p.read_bytes(), p.name)
    print_summary(mod)

    if args.json:
        Path(args.json).write_text(json.dumps(asdict(mod), indent=2))
        print(f"Wrote JSON to {args.json}")

    if args.c_header:
        Path(args.c_header).write_text(format_c_header(mod))
        print(f"Wrote C header to {args.c_header}")


if __name__ == "__main__":
    main()
