"""Fit the user's existing Lumen logo to the installer's black brand panels."""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--logo", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    logo = Image.open(args.logo).convert("RGBA")
    sidebar = Image.new("RGB", (656, 1256), "black")
    mark = logo.copy()
    mark.thumbnail((376, 460), Image.Resampling.LANCZOS)
    sidebar.paste(mark, ((656 - mark.width) // 2, 260), mark)
    font_path = Path("C:/Windows/Fonts/segoeuil.ttf")
    if not font_path.is_file():
        font_path = Path("C:/Windows/Fonts/segoeui.ttf")
    font = ImageFont.truetype(str(font_path), 84)
    draw = ImageDraw.Draw(sidebar)
    draw.text((328, 760), "Lumen", font=font, fill="white", anchor="mt")
    sidebar.save(args.output / "wizard.png")
    small = Image.new("RGBA", (160, 160), (0, 0, 0, 0))
    mark = logo.copy()
    mark.thumbnail((128, 128), Image.Resampling.LANCZOS)
    small.alpha_composite(mark, ((160 - mark.width) // 2, (160 - mark.height) // 2))
    small.save(args.output / "header.png")
    print("Prepared black installer panels from the existing user-provided logo.")


if __name__ == "__main__":
    main()
