import sys, os, zlib, struct
src, dst, scale, pad = sys.argv[1], sys.argv[2], 2, 14
os.makedirs(dst, exist_ok=True)
def png(path, w, h, rows):
    raw = b''.join(b'\x00' + r for r in rows)
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
for f in sorted(os.listdir(src)):
    if not f.endswith('.ppm'): continue
    d = open(os.path.join(src, f), 'rb').read()
    parts = d.split(b'\n', 3); w, h = map(int, parts[1].split()); px = parts[3]
    W, H = w * scale + 2 * pad, h * scale + 2 * pad
    bez = bytes((38, 38, 42))
    rows = []
    for y in range(H):
        sy = (y - pad) // scale
        if y < pad or y >= H - pad:
            rows.append(bez * W); continue
        line = px[sy * w * 3:(sy + 1) * w * 3]
        scaled = b''.join(line[x * 3:x * 3 + 3] * scale for x in range(w))
        rows.append(bez * pad + scaled + bez * pad)
    png(os.path.join(dst, f[:-4] + '.png'), W, H, rows)
print(len(os.listdir(dst)), 'PNGs')
