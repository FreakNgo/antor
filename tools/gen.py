"""Build helpers: interface IDs, hashed blocklist and app icon.
  gen.py iids <WebView2.h> <out.c>
  gen.py blocklist <hosts> <extra.txt> <out.bin>
  gen.py icon <out.ico>"""
import re, struct, sys

def iids(header, out):
    src = open(header, encoding="utf-8", errors="replace").read()
    pairs = re.findall(r'MIDL_INTERFACE\("([0-9a-fA-F-]{36})"\)\s+(\w+)', src)
    with open(out, "w") as f:
        f.write("/* generated from WebView2.h */\n#include <windows.h>\n")
        for u, name in pairs:
            p = u.split("-"); tail = p[3] + p[4]
            b = ",".join("0x" + tail[i:i+2] for i in range(0, 16, 2))
            f.write(f"const IID IID_{name} = {{0x{p[0]},0x{p[1]},0x{p[2]},{{{b}}}}};\n")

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
    hs = sorted({fnv(n) for n in names})
    open(out, "wb").write(struct.pack("<%dQ" % len(hs), *hs))
    print(f"blocklist: {len(hs)} domains, {len(hs)*8//1024} KB")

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

{"iids": iids, "blocklist": blocklist, "icon": icon}[sys.argv[1]](*sys.argv[2:])
