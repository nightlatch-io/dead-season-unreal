#!/usr/bin/env python3
"""Turns crash addresses into function names with Unreal's .sym file. symbols.py <file.sym> <hex address>..."""
import bisect, struct, sys
d = open(sys.argv[1], "rb").read(); n = struct.unpack_from("<I", d)[0]; R = struct.iter_unpack("<QIII", d[4:4 + n * 20]); rec = [r for r in R]; text = 4 + n * 20; keys = [r[0] for r in rec]
name = lambda o: "?" if o == 0xffffffff or text + o >= len(d) else d[text + o:text + o + 600].split(b"\n", 1)[0].split(b"\0", 1)[0].decode(errors="replace")
for a in sys.argv[2:]:
    x = int(a, 16) - 0x200000; i = bisect.bisect_right(keys, x) - 1; r = rec[i]; print(a, name(r[3]), name(r[2]).rsplit("/", 1)[-1], r[1] if r[1] != 0xffffffff else "")
