"""Render the built-in forest wallpaper (no third-party photos).
Usage: python3 -I wallpapers.py <out_dir>"""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 1920, 1080
rng = np.random.default_rng(7)

def noise(w, h, cell):
    s = rng.random((h // cell + 2, w // cell + 2))
    return np.asarray(Image.fromarray((s * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), np.float32) / 255

def forest(out):
    w, h = 2112, 1188
    def bez(p, n=600):
        p = np.array(p, float); t = np.linspace(0, 1, n)[:, None]
        return (1-t)**3*p[0] + 3*(1-t)**2*t*p[1] + 3*(1-t)*t**2*p[2] + t**3*p[3]
    roads = [(bez([(1180, -40), (1240, 300), (1090, 420), (1200, 640)]), 17),
             (bez([(1200, 640), (1100, 860), (760, 900), (-40, 1090)]), 19),
             (bez([(1200, 640), (1380, 700), (1700, 640), (2160, 930)]), 15),
             (bez([(1185, 600), (1260, 720), (1330, 800), (1290, 1230)]), 11)]
    ground = noise(w, h, 40) * .6 + noise(w, h, 8) * .4
    base = np.stack([8 + ground * 14, 17 + ground * 22, 13 + ground * 13], -1)
    img = Image.fromarray(base.astype(np.uint8))
    d = ImageDraw.Draw(img)
    for pts, wd in roads:
        q = [tuple(p) for p in pts]
        d.line(q, fill=(30, 36, 30), width=wd + 16, joint="curve")
        d.line(q, fill=(54, 58, 58), width=wd, joint="curve")
    near = Image.new("L", (w, h), 0); nd = ImageDraw.Draw(near)
    for pts, wd in roads: nd.line([tuple(p) for p in pts], fill=255, width=wd + 14, joint="curve")
    near = np.asarray(near)

    def sprite(r, col):
        S = 4; n = int(r * 3.4) * S; c = n / 2
        yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
        dx, dy = (xx - c) / (r * S), (yy - c) / (r * S)
        rad = np.sqrt(dx*dx + dy*dy); ang = np.arctan2(dy, dx)
        k = rng.integers(7, 12); ph = rng.uniform(0, 6.3)
        edge = 1 + .17 * np.sin(ang * k + ph) + .08 * np.sin(ang * (k*2+1) + ph*2)
        a = np.clip((edge - rad) * r * S / 2, 0, 1)
        lit = np.clip(.78 + (-dx - dy) * .42, .28, 1.45)
        lit *= 1 + .22 * np.sin(ang * k + ph) * np.clip(rad, 0, 1) - .10 * rad
        lit *= .82 + .36 * noise(n, n, max(2, S * 2))
        rgb = np.clip(np.array(col) * lit[..., None], 0, 255)
        crown = Image.fromarray(np.dstack([rgb, a * 255]).astype(np.uint8), "RGBA")
        sh = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        sa = crown.getchannel("A").point(lambda p: int(p * .62))
        sh.paste((1, 5, 4, 255), (int(r*S*.45), int(r*S*.5)), sa)
        sh.alpha_composite(crown)
        return sh.resize((n // S, n // S), Image.LANCZOS)

    cols = [(24, 49, 34), (31, 60, 38), (40, 72, 42), (20, 42, 33), (52, 80, 44), (27, 52, 40)]
    sprites = [sprite(rng.uniform(8, 17), cols[i % len(cols)]) for i in range(90)]
    patch = noise(w, h, 260)
    step = 15; spots = []
    for gy in range(-10, h + 20, step):
        for gx in range(-10, w + 20, step):
            spots.append((gy + rng.uniform(-7, 7), gx + rng.uniform(-7, 7)))
    spots.sort()
    rgba = img.convert("RGBA")
    for y, x in spots:
        xi, yi = int(np.clip(x, 0, w-1)), int(np.clip(y, 0, h-1))
        if near[yi, xi]: continue
        i = rng.integers(0, 30) * 3 % 90
        if patch[yi, xi] > .56: i = (i // 6 * 6 + rng.choice([1, 2, 4])) % 90
        s = sprites[i]
        ox, oy = int(x - s.width / 2), int(y - s.height / 2)
        if ox <= -s.width or oy <= -s.height or ox >= w or oy >= h: continue
        rgba.alpha_composite(s, (max(ox, 0), max(oy, 0)), (max(-ox, 0), max(-oy, 0)))
    res = np.asarray(rgba.convert("RGB").resize((W, H), Image.LANCZOS), np.float32)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    dist = np.sqrt(((xx - W*.55) / (W*.62)) ** 2 + ((yy - H*.42) / (H*.72)) ** 2)
    res *= np.clip(1.14 - dist * .55, .28, 1)[..., None] * (.8 + .4 * noise(W, H, 300))[..., None]
    Image.fromarray(np.clip(res, 0, 255).astype(np.uint8)).save(out, quality=74, optimize=True, progressive=True)

if __name__ == "__main__":
    forest(sys.argv[1] + "/forest.jpg")
