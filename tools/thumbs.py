"""Screenshot the two New Tab designs for the setup screen cards (run from the project root)."""
import asyncio, pathlib, shutil, tempfile
from playwright.async_api import async_playwright
from PIL import Image

async def main():
    res = pathlib.Path("res").resolve()
    async with async_playwright() as p:
        b = await p.chromium.launch()
        pg = await b.new_page(viewport={"width": 1120, "height": 700})
        await pg.route("https://home.antify/**", lambda r: r.fulfill(
            path=str(res / (r.request.url.split("/")[-1].split("?")[0] or "home.html"))))
        for t in (0, 1):
            await pg.goto(f"https://home.antify/?theme={t}")
            await pg.wait_for_timeout(1500)
            png = f"{tempfile.gettempdir()}/antify-thumb{t}.png"
            await pg.screenshot(path=png)
            Image.open(png).convert("RGB").resize((560, 350), Image.LANCZOS).save(res / f"thumb{t}.jpg", quality=82)
        await b.close()
asyncio.run(main())
