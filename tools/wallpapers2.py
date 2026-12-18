"""Draws the built-in wallpaper pack (no third-party pictures): 8 minimalist, 8 modern.
Usage: python3 -I tools/wallpapers2.py <out_dir>   ->  w0..w15.jpg and t0..t15.jpg"""
import sys, pathlib
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

W, H = 1600, 900
rng = np.random.default_rng(11)
Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
U, V = X / H, Y / H            # height-normalised coordinates, V in 0..1, U in 0..1.78

def hexc(s): return np.array([int(s[i:i + 2], 16) for i in (1, 3, 5)], np.float32)
def ramp(t, stops):
    """stops: [(pos, '#rrggbb')...] -> image of colours following t (any shape)."""
    t = np.clip(t, 0, 1); pos = [p for p, _ in stops]; out = np.zeros(t.shape + (3,), np.float32)
    for c in range(3): out[..., c] = np.interp(t, pos, [hexc(col)[c] for _, col in stops])
    return out
def smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def blur(a, s): return np.stack([gaussian_filter(a[..., c], s) for c in range(3)], -1) if a.ndim == 3 else gaussian_filter(a, s)
def vignette(img, k=.35):
    d = np.sqrt(((X / W - .5) * 1.4) ** 2 + ((Y / H - .5) * 1.1) ** 2)
    return img * (1 - k * d[..., None] ** 2)
def fbm1(n, octaves=5, seed=0):
    r = np.random.default_rng(seed); x = np.linspace(0, 1, n, dtype=np.float32); out = 0; amp = 1; tot = 0
    for o in range(octaves):
        f = 2 ** o * 1.6; out = out + amp * np.sin(2 * np.pi * (f * x * 1.0 + r.random())) * (.6 + .4 * r.random()); tot += amp; amp *= .5
    return out / tot
def noise2(cell, seed):
    r = np.random.default_rng(seed); s = r.random((H // cell + 3, W // cell + 3)).astype(np.float32)
    im = Image.fromarray(s).resize((W, H), Image.BICUBIC); return np.asarray(im)
def save(img, path, tpath):
    img = np.clip(img + rng.normal(0, 1.3, img.shape).astype(np.float32), 0, 255).astype(np.uint8)   # grain hides banding
    im = Image.fromarray(img); im.save(path, quality=76, optimize=True, subsampling=2)
    im.resize((320, 180), Image.LANCZOS).save(tpath, quality=74, optimize=True)
def stars(img, n, strength=1.0):
    ys, xs = rng.integers(0, H, n), rng.integers(0, W, n); b = rng.random(n) ** 3 * 200 * strength
    layer = np.zeros((H, W), np.float32); layer[ys, xs] = b; layer = gaussian_filter(layer, .7) * 3
    return img + layer[..., None] * np.array([1, 1, 1.05], np.float32)

# ---------------------------------------------------------------- minimalist
def m_midnight():
    return vignette(ramp(V, [(0, "#0a0f1e"), (1, "#1c2646")]), .3)
def m_dusk():
    return vignette(ramp(V, [(0, "#100e1c"), (.55, "#2b1f3d"), (1, "#5a3445")]), .3)
def m_ring():
    base = ramp(np.sqrt((U - 1.2) ** 2 + (V - .5) ** 2) / 1.4, [(0, "#25272e"), (1, "#101114")])
    d = np.abs(np.sqrt((U - 1.3) ** 2 + (V - .5) ** 2) - .33)
    return base + (np.exp(-(d / .0035) ** 2) * 120 + np.exp(-(d / .03) ** 2) * 10)[..., None]
def m_horizon():
    sky = ramp(V / .66, [(0, "#0b1022"), (1, "#27304f")]); gnd = ramp((V - .66) / .34, [(0, "#10131f"), (1, "#080a12")])
    img = np.where((V < .66)[..., None], sky, gnd)
    glow = np.exp(-(((U - .89) / .5) ** 2 + ((V - .66) / .12) ** 2))
    disc = smooth(.095, .088, np.sqrt((U - .89) ** 2 + (V - .66) ** 2)) * (V < .66)
    return img + glow[..., None] * np.array([70, 50, 60], np.float32) + disc[..., None] * np.array([215, 175, 160], np.float32) * .85
def m_hills():
    img = ramp(V, [(0, "#0d1517"), (1, "#16262a")])
    for i, (col, base, amp) in enumerate([("#1b3a3a", .58, .07), ("#15302f", .70, .06), ("#0f2423", .82, .05)]):
        ridge = base + amp * fbm1(W, 3, 20 + i)[None, :]
        img = np.where((V > ridge)[..., None], hexc(col) * (1 - .0 * i), img)
    return vignette(img, .25)
def m_lines():
    d = ((U * .8 + V * .6) * 34) % 1; line = np.exp(-((d - .5) / .05) ** 2)
    mask = np.exp(-(((U - .9) / .75) ** 2 + ((V - .5) / .55) ** 2))
    return ramp(V, [(0, "#0e1013"), (1, "#14161b")]) + (line * mask * 95)[..., None]
def m_moon():
    img = ramp(V, [(0, "#0b1226"), (1, "#18213b")]); d = np.sqrt((U - 1.25) ** 2 + (V - .34) ** 2)
    return vignette(img + np.exp(-(d / .28) ** 2)[..., None] * 22 + (smooth(.152, .146, d) * 190)[..., None] * np.array([1, .98, .93], np.float32), .25)
def m_waves():
    img = ramp(V, [(0, "#0a0c11"), (1, "#10141c")]); acc = np.zeros((H, W), np.float32)
    for i in range(9):
        y = .30 + i * .05 + .03 * np.sin(U * (2.2 + i * .12) + i * .6) + .015 * np.sin(U * 6 + i)
        acc += np.exp(-((V - y) / .0028) ** 2) * (.35 + .65 * i / 8)
    return img + acc[..., None] * np.array([70, 95, 130], np.float32)

# ---------------------------------------------------------------- modern
def z_aurora():
    img = ramp(V, [(0, "#03050c"), (1, "#0a1a30")]); acc = np.zeros((H, W, 3), np.float32)
    for i in range(3):
        yc = .62 + i * .05 + .09 * np.sin(U * (1.0 + .3 * i) + i * 1.9) + .03 * np.sin(U * 3.1 + i)
        r1 = np.random.default_rng(30 + i).random(W // 5 + 3).astype(np.float32)
        ray = np.interp(np.arange(W) / 5, np.arange(len(r1)), r1)
        ray = gaussian_filter(ray, 1.2); ray = (ray - ray.min()) / (ray.max() - ray.min() + 1e-6)
        ray = (.25 + .75 * ray)[None, :]
        up = np.exp(-np.clip(yc - V, 0, 9) / (.13 + .05 * ray)) * (V < yc)
        down = np.exp(-np.clip(V - yc, 0, 9) / .012) * (V >= yc)
        band = (up + down) * ray * (.55 + .45 * np.sin(U * 1.7 + i * 2) ** 2)
        col = ramp((U / 1.78 + i * .18) % 1, [(0, "#34f0a8"), (.55, "#3aa8ff"), (1, "#b266ff")])
        acc += band[..., None] * col * .5
    return stars(img + blur(acc, 2.2) * 1.2 + blur(acc, 12) * .5, 900)
def z_mesh():
    pts = [(.1, .2, "#ff4f8b"), (.55, .05, "#7b2ff7"), (.95, .35, "#1fd1f9"), (.3, .95, "#ff7a59"), (1.3, .85, "#4b3bd6"), (.7, .6, "#e2399b")]
    num = 0; den = 0
    for x, y, c in pts:
        wgt = np.exp(-(((U - x * 1.78) ** 2 + (V - y) ** 2) / .16)); num = num + wgt[..., None] * hexc(c); den = den + wgt
    return vignette(num / den[..., None] * .8, .35)
def z_synth():
    hz = .60; sky = ramp(V / hz, [(0, "#0d0221"), (.55, "#3b0f6b"), (.85, "#c2307f"), (1, "#ff8a3d")])
    cx, cy, r = .89, .45, .24; d = np.sqrt((U - cx) ** 2 + (V - cy) ** 2)
    sun = ramp((V - (cy - r)) / (2 * r), [(0, "#ffe45e"), (1, "#ff2d8a")]) * smooth(r, r - .004, d)[..., None]
    cut = ((V - cy) > 0) & (np.sin((V - cy) * 150 / (.4 + (V - cy) * 3)) > .25 + (V - cy) * 1.5)
    sun = sun * (~cut)[..., None]; img = np.where((d < r)[..., None], sun, sky)
    img = img + (np.exp(-(d / .32) ** 2) * (d >= r))[..., None] * np.array([90, 20, 70], np.float32)
    dep = .09 / np.maximum(V - hz, 1e-3); xw = (U - .89) * dep * 3.3; gx = np.abs(((xw + .5) % 1) - .5); gz = np.abs(((dep * 2.2) % 1) - .5)
    lines = np.maximum(np.exp(-(gx / (.03 * (1 + dep * .15))) ** 2), np.exp(-(gz / (.05 * (1 + dep * .15))) ** 2)) * np.exp(-dep * .12)
    ground = ramp((V - hz) / (1 - hz), [(0, "#2a0a4a"), (1, "#0a0216")]) + (lines * 230)[..., None] * np.array([1, .2, .85], np.float32) * .85
    img = np.where((V > hz)[..., None], ground, img)
    return img + (np.exp(-((V - hz) / .02) ** 2) * 80)[..., None] * np.array([1, .55, .6], np.float32)
def z_mountains():
    img = ramp(V / .75, [(0, "#1b1840"), (.45, "#5b3d7a"), (.8, "#e48a82"), (1, "#ffd1a1")])
    d = np.sqrt((U - 1.0) ** 2 + (V - .62) ** 2); img = img + np.exp(-(d / .35) ** 2)[..., None] * np.array([70, 40, 20], np.float32)
    layers = [("#6c5a9c", .50, .07, .52), ("#51407f", .58, .08, .42), ("#3a2c63", .67, .09, .30), ("#271d49", .78, .08, .16), ("#150f2c", .90, .06, 0)]
    for i, (col, base, amp, fog) in enumerate(layers):
        ridge = base + amp * (fbm1(W, 6, 40 + i)[None, :] * .8 + .25 * np.abs(fbm1(W, 4, 90 + i))[None, :])
        mask = smooth(0, 1.6 / H, V - ridge)[..., None]
        shade = hexc(col) * (1 - .15 * np.clip((V - ridge) * 6, 0, 1)[..., None]) + (V - ridge)[..., None].clip(0, .3) * 0
        mist = np.exp(-np.clip(V - ridge, 0, 1) * 9)[..., None] * fog * np.array([225, 150, 150], np.float32)
        img = img * (1 - mask) + (shade + mist) * mask
    return img
def z_flow():
    img = ramp(V, [(0, "#050b1a"), (1, "#0a1f3a")]); acc = np.zeros((H, W, 3), np.float32); n = 70
    for i in range(n):
        t = i / (n - 1)
        y = .5 + .28 * np.sin(U * 1.5 + t * 3.0) * (1 - .35 * t) + (t - .5) * .38 + .06 * np.sin(U * 3.5 - t * 6)
        col = ramp(np.array([t]), [(0, "#27e0d0"), (.5, "#4b7bff"), (1, "#e04bd8")])[0]
        acc += (np.exp(-((V - y) / .0026) ** 2) * (.4 + .6 * np.sin(U * 2 + t * 5) ** 2))[..., None] * col
    return img + blur(acc, 1.2) * 1.15 + blur(acc, 9) * .9
def z_poly():
    from scipy.spatial import Delaunay
    cols, rows = 16, 9; pts = []
    for j in range(rows + 1):
        for i in range(cols + 1):
            jx, jy = (rng.random(2) - .5) * .7 if 0 < i < cols and 0 < j < rows else (0, 0)
            pts.append(((i + jx) / cols * W, (j + jy) / rows * H))
    pts = np.array(pts); tri = Delaunay(pts); im = Image.new("RGB", (W, H)); dr = ImageDraw.Draw(im)
    for s in tri.simplices:
        c = pts[s].mean(0); t = (c[0] / W * .6 + c[1] / H * .4)
        col = ramp(np.array([t]), [(0, "#1a2a6c"), (.5, "#b21f6f"), (1, "#fdbb2d")])[0] * (.62 + rng.random() * .38)
        dr.polygon([tuple(p) for p in pts[s]], fill=tuple(int(v) for v in col), outline=tuple(int(v) for v in col))
    return vignette(np.asarray(im, np.float32), .3)
def z_city():
    img = ramp(V, [(0, "#070b1d"), (.6, "#1b2a55"), (1, "#51467a")]); d = np.sqrt((U - .45) ** 2 + (V - .22) ** 2)
    img = img + np.exp(-(d / .22) ** 2)[..., None] * 28 + (smooth(.06, .056, d) * 235)[..., None]
    img = stars(img, 500, .8); im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)); dr = ImageDraw.Draw(im)
    for layer, (col, hmin, hmax, wmin, wmax, base) in enumerate([((44, 48, 92), 90, 330, 40, 90, 640), ((24, 26, 56), 130, 420, 50, 110, 720), ((9, 10, 22), 160, 520, 60, 140, 800)]):
        x = -30
        while x < W:
            bw = int(rng.integers(wmin, wmax)); bh = int(rng.integers(hmin, hmax)); dr.rectangle([x, base - bh + (800 - base) // 2, x + bw, H], fill=col)
            if layer == 2:
                for wy in range(base - bh + 40, H - 30, 22):
                    for wx in range(x + 8, x + bw - 10, 16):
                        if rng.random() < .22: dr.rectangle([wx, wy, wx + 6, wy + 9], fill=(255, int(rng.integers(190, 225)), int(rng.integers(110, 150))))
            x += bw + int(rng.integers(0, 6))
    return np.asarray(im, np.float32)
def z_planet():
    img = ramp(V, [(0, "#02030a"), (1, "#080b1e")])
    n = noise2(180, 1) * .55 + noise2(60, 2) * .3 + noise2(20, 3) * .15
    img = img + (np.clip(n - .42, 0, 1) ** 1.6)[..., None] * np.array([90, 40, 130], np.float32) * .9
    img = stars(img, 1400)
    cx, cy, r = .89, 2.05, 1.36; d = np.sqrt((U - cx) ** 2 + (V - cy) ** 2)
    rim = np.exp(-((d - r) / .006) ** 2) * (d >= r - .004)
    glow = np.exp(-np.clip(d - r, 0, 9) / .045) * (d >= r)
    body = ramp(np.clip((d - (r - .22)) / .22, 0, 1), [(0, "#030512"), (1, "#0f2a55")]) * (d < r)[..., None]
    img = np.where((d < r)[..., None], body, img)
    return img + glow[..., None] * np.array([40, 120, 255], np.float32) * .75 + rim[..., None] * np.array([150, 220, 255], np.float32)

MINIMAL = [("Midnight", m_midnight), ("Dusk", m_dusk), ("Ring", m_ring), ("Horizon", m_horizon),
           ("Hills", m_hills), ("Lines", m_lines), ("Moon", m_moon), ("Waves", m_waves)]
MODERN = [("Aurora", z_aurora), ("Mesh", z_mesh), ("Synthwave", z_synth), ("Dusk peaks", z_mountains),
          ("Flow", z_flow), ("Facets", z_poly), ("City night", z_city), ("Orbit", z_planet)]

if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
    for i, (name, fn) in enumerate(MINIMAL + MODERN):
        save(fn(), out / f"w{i}.jpg", out / f"t{i}.jpg"); print(i, name, (out / f"w{i}.jpg").stat().st_size // 1024, "KB")
