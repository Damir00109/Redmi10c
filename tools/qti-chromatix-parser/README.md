# qti-chromatix-parser

Zero-dependency parser and drag-and-drop Web GUI for Qualcomm **QTI Chromatix `Parameter Parser V2.0.0`** camera sensor module binaries (`com.qti.sensormodule.*.bin` from Android `/vendor/lib64/camera/`).

Built to make mainline Linux / V4L2 camera bringup on Qualcomm Snapdragon phones easier by extracting the exact factory sensor init tables, resolution/mode tables, MIPI CSI-2 lane configuration, pixel clock, and timing directly from the device's own vendor partition.

## Features

- **Zero-install Drag-and-Drop Web GUI** ([`index.html`](index.html)): Open locally in any browser (or via `python3 chromatix_parser.py --gui`). Runs 100% client-side — files never leave your machine.
- **Zero-dependency Python 3 CLI & library** (`chromatix_parser.py`):
  - Human-readable sensor & MIPI mode summary
  - Full JSON export (`--json`)
  - Ready-to-use Linux V4L2 C header export (`--c-header`) with `struct chromatix_reg` tables
  - SHA-256 footer verification

## Quick Start

### Web GUI (easiest)
Just open `index.html` in your browser, or run:
```bash
python3 chromatix_parser.py --gui
```
Then drag and drop any `com.qti.sensormodule.*.bin` file onto the window.

### CLI
```bash
# Print sensor & mode summary
python3 chromatix_parser.py com.qti.sensormodule.mot_borneo_s5k4h7_ofilm.bin

# Export Linux V4L2 C header
python3 chromatix_parser.py com.qti.sensormodule.mot_borneo_s5k4h7_ofilm.bin --c-header s5k4h7.h

# Export full JSON
python3 chromatix_parser.py com.qti.sensormodule.mot_borneo_s5k4h7_ofilm.bin --json s5k4h7.json
```

## Binary Format (`Parameter Parser V2.0.0`)

| Region | Offset | Layout |
|---|---|---|
| **Header** | `0x00..0xa0` | `"QTI Chromatix Header"` (28B), `u32 total_size` (`0x1c`), `u32 version` (`0x20`), parser version string (`0x28`), `u32 section_table_off` (`0x98`), `u32 num_sections` (`0x9c`) |
| **Section Table** | `section_table_off` | `num_sections` × 24B: `(u64 id, u64 offset, u64 size)` — `0` = symbols, `1` = data blob, `2` = SHA-256 |
| **Section 0 (Symbols)** | `sec[0].offset` | 72-byte entries: `(u64 sym_id, char name[32], u64 flags, u64 kind, u64 data_offset, u64 data_size)` |
| **Section 1 (Data Blob)** | `sec[1].offset` | Flat structs where dynamic arrays are `(u64 count, u64 sym_id)` pairs referencing Section 0. Each `regSetting` entry is 80 bytes (`addr`, `val` sym, `addr_type`, `data_type`, `op`, `delay_us` sym). |
| **Section 2 (Hash)** | `sec[2].offset` | 32-byte SHA-256 digest of bytes `0..sec[2].offset` |

## License

MIT
