"""Build helpers: hashed blocklist and app icon.
  gen.py blocklist <hosts> <extra.txt> <out.bin>
  gen.py icon <out.ico>"""
import sys

def fnv(s):
    h = 0xcbf29ce484222325
    for c in s.encode():
        h = ((h ^ c) * 0x100000001b3) & 0xffffffffffffffff
    return h

def blocklist(hosts, extra, out):
    names = set()
    for line in open(hosts, encoding="utf-8", errors="replace"):
        p = line.split()
        if len(p) >= 2 and p[0] == "0.0.0.0" and "." in p[1] and p[1] != "0.0.0.0":
            names.add(p[1].lower())
    for line in open(extra):
        line = line.strip().lower()
        if line and not line.startswith("#"):
            names.add(line)
    # the browser checks every parent domain too, so a listed parent covers its subdomains
    def covered(n):
        parts = n.split(".")
        return any(".".join(parts[i:]) in names for i in range(1, len(parts) - 1))
    keep = [n for n in names if not covered(n)]
    hs = sorted({fnv(n) >> 24 for n in keep})       # 40 bits per entry is plenty
    open(out, "wb").write(b"".join(h.to_bytes(5, "big") for h in hs))
    print(f"blocklist: {len(names)} domains as {len(hs)} entries, {len(hs)*5//1024} KB")

def icon(out):
    from PIL import Image, ImageDraw
    n = 1024
    im = Image.new("RGBA", (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle([32, 32, n-32, n-32], 230, fill=(17, 22, 36, 255))
    d.ellipse([292, 292, 732, 732], fill=(79, 140, 255, 255))
    ring = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    ImageDraw.Draw(ring).ellipse([120, 392, 904, 632], outline=(255, 255, 255, 255), width=52)
    ring = ring.rotate(24, resample=Image.BICUBIC)
    im.alpha_composite(ring)
    im.resize((256, 256), Image.LANCZOS).save(out, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 256)])

{"blocklist": blocklist, "icon": icon}[sys.argv[1]](*sys.argv[2:])
