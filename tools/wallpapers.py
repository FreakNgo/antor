"""Render the two built-in wallpapers (no third-party photos).
Usage: python3 -I wallpapers.py <blue_marble.jpg> <out_dir>
Earth texture: NASA Blue Marble (public domain)."""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 1920, 1080
rng = np.random.default_rng(7)

def noise(w, h, cell):
    s = rng.random((h // cell + 2, w // cell + 2))
    return np.asarray(Image.fromarray((s * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), np.float32) / 255

def space(tex_path, out):
    tex = np.asarray(Image.open(tex_path).convert("RGB").resize((2048, 1024), Image.LANCZOS), np.float32)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    img = np.zeros((H, W, 3), np.float32) + np.array([3, 5, 10], np.float32)
    for n, lo, hi in ((2600, 40, 130), (260, 130, 255)):
        img[rng.integers(0, H, n), rng.integers(0, W, n)] = rng.uniform(lo, hi, n)[:, None]
    # Earth: orthographic globe, larger than the frame so the limb crosses the windows
    cx, cy, R = W * 0.56, H * 1.02, H * 0.90
    x, y = (xx - cx) / R, (cy - yy) / R
    r2 = x * x + y * y
    z = np.sqrt(np.clip(1 - r2, 0, 1))
    tilt, spin = np.radians(24), np.radians(62)
    y3 = y * np.cos(tilt) + z * np.sin(tilt)
    z3 = -y * np.sin(tilt) + z * np.cos(tilt)
    lat = np.arcsin(np.clip(y3, -1, 1)); lon = np.arctan2(x, z3) + spin
    u = ((lon / (2 * np.pi) + 0.5) % 1 * 2047).astype(int); v = ((0.5 - lat / np.pi) * 1023).astype(int)
    earth = tex[v, u] * 1.08
    cl = noise(W, H, 90) * .55 + noise(W, H, 34) * .3 + noise(W, H, 11) * .15
    cl = np.clip((cl - .50) * 3.2, 0, 1)[..., None]
    earth = earth * (1 - cl * .8) + 232 * cl * .8
    light = np.clip(x * -.45 + y * .55 + z * .70, 0, 1)[..., None]
    earth *= 0.12 + 0.95 * light
    rim = np.clip((r2 - .72) / .28, 0, 1)[..., None]
    earth = earth * (1 - rim * .55) + np.array([80, 150, 255]) * rim * .55
    a = np.clip((1 - np.sqrt(r2)) * R / 1.5, 0, 1)[..., None]
    glow = np.where(r2 > 1, np.exp(-(np.sqrt(r2) - 1) * R / 16), 0)[..., None]
    img += glow * np.array([60, 130, 255]) * .8
    img = img * (1 - a) + earth * a
    view = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))

    # Cupola: round centre window + six trapezoids, drawn 2x for smooth edges
    S, ox, oy = 2, W / 2, H * 0.50
    mask = Image.new("L", (W * S, H * S), 0); d = ImageDraw.Draw(mask)
    def P(rad, deg):
        t = np.radians(deg); return ((ox + rad * np.cos(t)) * S, (oy - rad * np.sin(t)) * S)
    d.ellipse([(ox - 215) * S, (oy - 215) * S, (ox + 215) * S, (oy + 215) * S], fill=255)
    panes = []
    for k in range(6):
        a0, a1 = 60 * k + 3.5, 60 * k + 56.5
        pts = [P(285, a0 + 2), P(285, (a0 + a1) / 2), P(285, a1 - 2), P(560, a1), P(575, (a0 + a1) / 2), P(560, a0)]
        d.polygon(pts, fill=255); panes.append(pts)
    mask = mask.filter(ImageFilter.GaussianBlur(5)).point(lambda p: 255 if p > 140 else 0)
    frame = Image.new("RGB", (W * S, H * S), (13, 14, 17)); f = ImageDraw.Draw(frame)
    for k in range(6):
        f.line([P(228, 60 * k), P(1400, 60 * k)], fill=(30, 32, 37), width=30 * S)
        f.line([P(228, 60 * k), P(1400, 60 * k)], fill=(46, 48, 54), width=3 * S)
        for rad in range(300, 620, 45):
            for off in (-21, 21):
                px, py = P(rad, 60 * k); t = np.radians(60 * k)
                px += -np.sin(t) * off * S; py += -np.cos(t) * off * S
                f.ellipse([px - 4 * S, py - 4 * S, px + 4 * S, py + 4 * S], fill=(58, 60, 66))
    for pts in panes:
        f.line(pts + [pts[0]], fill=(52, 55, 62), width=22 * S, joint="curve")
        f.line(pts + [pts[0]], fill=(20, 22, 26), width=9 * S, joint="curve")
    for rad, col, wd in ((250, (44, 47, 53), 30), (232, (74, 77, 84), 5), (222, (18, 19, 23), 12)):
        f.ellipse([(ox - rad) * S, (oy - rad) * S, (ox + rad) * S, (oy + rad) * S], outline=col, width=wd * S)
    for k in range(24):
        px, py = P(250, k * 15 + 7)
        f.ellipse([px - 4 * S, py - 4 * S, px + 4 * S, py + 4 * S], fill=(92, 95, 102))
    frame = frame.resize((W, H), Image.LANCZOS); mask = mask.resize((W, H), Image.LANCZOS)
    fr = np.asarray(frame, np.float32) * (0.75 + 0.5 * noise(W, H, 6)[..., None])
    frame = Image.fromarray(np.clip(fr, 0, 255).astype(np.uint8))
    res = np.asarray(Image.composite(view, frame, mask), np.float32)
    dist = np.sqrt(((xx - ox) / (W * .5)) ** 2 + ((yy - oy) / (H * .62)) ** 2)
    res *= np.clip(1.12 - dist * .62, .08, 1)[..., None]
    Image.fromarray(np.clip(res, 0, 255).astype(np.uint8)).save(out, quality=80, optimize=True, progressive=True)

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
    space(sys.argv[1], sys.argv[2] + "/space.jpg")
    forest(sys.argv[2] + "/forest.jpg")
