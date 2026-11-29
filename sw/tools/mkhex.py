# .bin dosyasini Venom32'nin 4 bayt seridine (program0..3.hex) boler, 64 KB'a tamamlar
import sys
d = open(sys.argv[1], 'rb').read()
out = sys.argv[2] if len(sys.argv) > 2 else '.'
d += b'\0' * (65536 - len(d))
for k in range(4):
    with open(f'{out}/program{k}.hex', 'w') as f:
        f.write('\n'.join('%02x' % d[i + k] for i in range(0, 65536, 4)) + '\n')
