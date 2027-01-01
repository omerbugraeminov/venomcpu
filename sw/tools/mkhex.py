# Copyright (c) 2026 Ömer Buğra Eminov
# SPDX-License-Identifier: GPL-3.0-only
# Source: https://github.com/omerbugraeminov/venomcpu

# Splits a .bin into Venom32's 4 byte lanes (program0..3.hex), padded to 64 KB
import sys
d = open(sys.argv[1], 'rb').read()
out = sys.argv[2] if len(sys.argv) > 2 else '.'
d += b'\0' * (65536 - len(d))
for k in range(4):
    with open(f'{out}/program{k}.hex', 'w') as f:
        f.write('\n'.join('%02x' % d[i + k] for i in range(0, 65536, 4)) + '\n')
