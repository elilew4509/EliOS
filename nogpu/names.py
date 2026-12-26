#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""names.py OUT.S LIBRARY...: a source with every function that these libraries have. All of them are one: it returns 0."""
import subprocess
import sys

names = set()
for library in sys.argv[2:]:
    listing = subprocess.run(["readelf", "--dyn-syms", "-W", library], stdout=subprocess.PIPE, text=True, check=True).stdout
    found = {f[7] for f in map(str.split, listing.splitlines()) if len(f) > 7 and f[4] in ("GLOBAL", "WEAK") and f[6] != "UND"}
    if not found:
        sys.exit(f"{library} has no names")
    names |= found - {"_init", "_fini"}
with open(sys.argv[1], "w") as out:
    out.write(".text\n.balign 16\n")
    for name in sorted(names):
        out.write(f".globl {name}\n.type {name}, %function\n{name}:\n")
    out.write("""#if defined(__aarch64__)
	mov x0, #0
	ret
#elif defined(__x86_64__)
	xor %eax, %eax
	ret
#else
#error "which processor?"
#endif
.section .note.GNU-stack,"",%progbits
""")
