#!/usr/bin/env python3
"""Make acr_sjis_table.inc: Shift-JIS (Windows code page 932, which adds
NEC's circled numbers and the like to JIS X 0208) to Unicode, from
Python's own codec. Lead bytes 0x81-0x9F and 0xE0-0xFC, trail bytes
0x40-0xFC; 0 = not a character.

    python3 -I tools/acr_import/sjis_table.py > tools/acr_import/acr_sjis_table.inc
"""

LEADS = list(range(0x81, 0xA0)) + list(range(0xE0, 0xFD))
TRAILS = range(0x40, 0xFD)


def main():
    print("/* Made by tools/acr_import/sjis_table.py: Shift-JIS (cp932) to Unicode.")
    print(" * Row = lead byte (0x81-0x9F, then 0xE0-0xFC), column = trail byte - 0x40. */")
    print(f"#define ACR_SJIS_TRAILS {len(TRAILS)}")
    print(f"static const uint16_t k_sjis[{len(LEADS)}][ACR_SJIS_TRAILS] = {{")
    for lead in LEADS:
        row = []
        for trail in TRAILS:
            try:
                ch = bytes((lead, trail)).decode("cp932")
                row.append(ord(ch) if len(ch) == 1 and ord(ch) < 0x10000 else 0)
            except UnicodeDecodeError:
                row.append(0)
        print("    {" + ",".join(f"0x{c:04X}" if c else "0" for c in row) + "},")
    print("};")


if __name__ == "__main__":
    main()
