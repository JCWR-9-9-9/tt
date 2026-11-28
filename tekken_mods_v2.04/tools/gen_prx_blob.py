#!/usr/bin/env python3
"""Generate installer/installer/prx_blob.h from a built tekken_combo_macro.prx."""
import sys

def main():
    if len(sys.argv) != 3:
        print("Usage: gen_prx_blob.py <input.prx> <output_prx_blob.h>", file=sys.stderr)
        sys.exit(1)
    in_path, out_path = sys.argv[1], sys.argv[2]
    with open(in_path, "rb") as f:
        data = f.read()
    if len(data) < 4 or data[:4] != b"\x4f\x15\x3d\x1d":
        raise ValueError(f"Invalid PRX magic: {data[:4].hex()}")
    lines = [
        "/* Embedded GoldHEN PRX tekken_combo_macro v2.25 (the notation screen is a real 5-row menu: Up/Down move the cursor so Save and Back are reachable, and L1/R1 switch the character group instead of Up/Down). Installer never reads /app0 after jailbreak. */",
        "static const unsigned char combo_prx[]={",
    ]
    for i in range(0, len(data), 24):
        chunk = data[i:i+24]
        lines.append(",".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    lines.append(f"static const unsigned int combo_prx_len={len(data)};")
    with open(out_path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"Wrote {out_path} ({len(data)} bytes)")

if __name__ == "__main__":
    main()
