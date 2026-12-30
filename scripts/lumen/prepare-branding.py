"""Build branding from the user's PNG. No generated/reconstructed artwork."""
from base64 import b64encode
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2] / "program_info"
source = Image.open(ROOT / "branding/lumen-source.png").convert("RGBA")
# The supplied picture has a black matte. Keep the actual gray/white artwork;
# remove only near-black pixels, including the negative space inside the bulb.
pixels = source.get_flattened_data() if hasattr(source, "get_flattened_data") else source.getdata()
source.putdata([(r, g, b, 0 if max(r, g, b) <= 8 else a) for r, g, b, a in pixels])
art = source.crop(source.getbbox())
canvas = Image.new("RGBA", (1024, 1024))
scale = 880 / max(art.size)
art = art.resize((round(art.width * scale), round(art.height * scale)), Image.Resampling.LANCZOS)
canvas.alpha_composite(art, ((1024 - art.width) // 2, (1024 - art.height) // 2))
canvas.save(ROOT / "branding/lumen.png", optimize=True)
canvas.resize((256, 256), Image.Resampling.LANCZOS).save(ROOT / "local.lumen.Lumen_256.png", optimize=True)
icon = Image.new("RGBA", (1024, 1024))
ImageDraw.Draw(icon).rounded_rectangle((0, 0, 1023, 1023), radius=220, fill="black")
# The desktop/taskbar badge needs generous breathing room. Do not shrink the
# transparent application logo or the separate native titlebar glyph.
badge_art = canvas.resize((744, 744), Image.Resampling.LANCZOS)
icon.alpha_composite(badge_art, (140, 140))
icon.save(ROOT / "branding/lumen-icon.png", optimize=True)
icon.save(ROOT / "lumen.ico", sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)])
canvas.save(ROOT / "lumen-caption.ico", sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64)])
icon.save(ROOT / "lumen.icns")
encoded = b64encode((ROOT / "branding/lumen.png").read_bytes()).decode("ascii")
(ROOT / "local.lumen.Lumen.svg").write_text(
    '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="1024" height="1024" viewBox="0 0 1024 1024">'
    '<image width="1024" height="1024" xlink:href="data:image/png;base64,' + encoded + '"/></svg>\n', encoding="utf-8")
print("Prepared Lumen PNG, Windows ICO, ICNS, and SVG from the supplied logo.")
