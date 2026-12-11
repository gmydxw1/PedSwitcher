"""The README banner (docs/readme/banner.jpg): python3 build_banner.py
Sources: in-game screenshots (1920x1080 copies of the PS5's 4K PNGs): the phones (menu.jpg, look.jpg) and the framed photo (scene.jpg, also the background). The icon is drawn here.
Made like FruitBasket's banner (github.com/hadobedo/FruitBasket, docs/readme/banner). Fonts: Barlow (SIL OFL 1.1, OFL.txt)."""
from pathlib import Path

import numpy as np
from PIL import Image, ImageCms, ImageDraw, ImageFilter, ImageFont, ImageOps

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUTPUT = HERE.parent / "banner.jpg"
TITLE, SUBTITLE = "PedSwitcher", "A FruitBasket app"
TAGLINE = ["Play as any ped in GTA VI,", "or wear their look."]
FOOTER = "PS5 · Open source (GPL-3.0)"
SIZE = (1600, 800)
LANCZOS = Image.Resampling.LANCZOS
DARK, LIGHT, BASE = "#14202e", "#6f93bd", (17, 21, 28)      # the background's tone (the app's blue)
ACCENT = "#7db4ff"


def background():
    street = Image.open(HERE / "scene.jpg").convert("RGB")
    k = street.width / 3840                     # (crop measured on the 4K original)
    street = street.crop(tuple(round(v * k) for v in (365, 230, 3645, 1870))).resize(SIZE, LANCZOS)
    street = street.filter(ImageFilter.GaussianBlur(3.5))
    street = ImageOps.colorize(ImageOps.grayscale(street), DARK, LIGHT)
    x = np.linspace(0, 1, SIZE[0])[None, :]
    y = np.linspace(0, 1, SIZE[1])[:, None]
    light = np.exp(-((x - .76) / .44) ** 2 - ((y - .40) / .91) ** 2)
    strength = (.035 + .44 * light)[:, :, None]
    pixels = np.asarray(street) * strength + np.array(BASE) * (1 - strength)
    return Image.fromarray(pixels.astype("uint8")).convert("RGBA")


def handset(path, corners):
    # The phone's screen (corners: upper left, lower left, lower right, upper right, at 960 px wide), squared up and
    # put in a plain phone body (the photographed one is half covered by the hand).
    original = Image.open(path).convert("RGB")
    coords = tuple(n * original.width / 960 for point in corners for n in point)
    w, h = 600, 1150
    screen = original.transform((w, h), Image.Transform.QUAD, coords, Image.Resampling.BICUBIC)
    side, top = 34, 120
    body = Image.new("RGBA", (w + 2 * side, h + 2 * top))
    d = ImageDraw.Draw(body)
    d.rounded_rectangle((0, 0, body.width - 1, body.height - 1), radius=110, fill="#e9e6e3")
    d.rounded_rectangle((6, 6, body.width - 7, body.height - 7), radius=104, outline="#c9c4bf", width=4)
    d.rounded_rectangle((body.width / 2 - 70, 52, body.width / 2 + 70, 68), radius=8, fill="#3a3a3c")
    d.ellipse((body.width / 2 + 95, 50, body.width / 2 + 115, 70), fill="#3a3a3c")
    d.rounded_rectangle((body.width / 2 - 45, body.height - 70, body.width / 2 + 45, body.height - 44), radius=13, fill="#3a3a3c")
    mask = Image.new("L", (w, h))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius=18, fill=255)
    body.paste(screen, (side, top), mask)
    return body


def place_handset(canvas, image, width, angle, center):
    image = image.rotate(angle, Image.Resampling.BICUBIC, expand=True)
    image = image.resize((round(image.width * width / 668), round(image.height * width / 668)), LANCZOS)
    pos = (round(center[0] - image.width / 2), round(center[1] - image.height / 2))
    shadow = Image.new("RGBA", SIZE)
    shadow.paste((0, 0, 0, 185), (pos[0] + 2, pos[1] + 15, pos[0] + 2 + image.width, pos[1] + 15 + image.height), image.getchannel("A"))
    canvas.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(18)))
    canvas.alpha_composite(image, pos)


def label(draw, xy, text, size, color, weight="Regular"):
    draw.text(xy, text, font=ImageFont.truetype(str(HERE / f"Barlow-{weight}.ttf"), size), fill=color, anchor="lt")


banner = background()
menu = handset(HERE / "menu.jpg", [(402, 121), (351, 455), (535, 479), (585, 130)])


def photo_card(path, box, size, radius=34):   # an in-game photo (box measured on the 4K original), rounded, with a shadow
    im = Image.open(path).convert("RGB")
    k = im.width / 3840
    card = im.crop(tuple(round(v * k) for v in box)).resize(size, LANCZOS).convert("RGBA")
    mask = Image.new("L", size); ImageDraw.Draw(mask).rounded_rectangle((0, 0, size[0] - 1, size[1] - 1), radius=radius, fill=255)
    card.putalpha(mask)
    return card


look = handset(HERE / "look.jpg", [(404, 120), (354, 450), (535, 475), (585, 129)])
place_handset(banner, look, 262, -5, (1335, 425))
place_handset(banner, menu, 280, 3, (1005, 395))

# a framed portrait at the phones' lower left: the two of them by the trailer
photo = photo_card(HERE / "scene.jpg", (1380, 600, 2280, 1725), (204, 255), radius=4)
frame = Image.new("RGBA", (photo.width + 28, photo.height + 70))
ImageDraw.Draw(frame).rounded_rectangle((0, 0, frame.width - 1, frame.height - 1), radius=8, fill="#f4f1ec")
frame.alpha_composite(photo, (14, 14))
frame = frame.rotate(7, Image.Resampling.BICUBIC, expand=True)
pos = (748, 405)
shadow = Image.new("RGBA", SIZE)
shadow.paste((0, 0, 0, 170), (pos[0] + 4, pos[1] + 14, pos[0] + 4 + frame.width, pos[1] + 14 + frame.height), frame.getchannel("A"))
banner.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(14)))
banner.alpha_composite(frame, pos)


def draw_icon(n=94):   # two people, one in front: blue tile, white figures
    k = 4; S = n * k
    icon = Image.new("RGBA", (S, S))
    d = ImageDraw.Draw(icon)
    top, bottom = np.array([77, 163, 255]), np.array([26, 94, 214])
    for y in range(S): d.line((0, y, S, y), fill=tuple(int(v) for v in top + (bottom - top) * y / S))
    def person(cx, cy, r, fill):
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill)
        d.rounded_rectangle((cx - 1.9 * r, cy + 1.25 * r, cx + 1.9 * r, cy + 4.2 * r), radius=1.6 * r, fill=fill)
    person(S * .62, S * .27, S * .11, (255, 255, 255, 150))
    person(S * .42, S * .36, S * .13, (255, 255, 255, 255))
    mask = Image.new("L", (S, S)); ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=22 * k, fill=255)
    bg = Image.new("RGBA", (S, S)); bg.paste(icon, (0, 0), mask)
    return bg.resize((n, n), LANCZOS)


icon = draw_icon()
banner.alpha_composite(icon, (100, 155))
draw = ImageDraw.Draw(banner)
label(draw, (96, 275), TITLE, 110, "#f7fbff", "SemiBold")
label(draw, (101, 380), SUBTITLE, 45, ACCENT, "SemiBold")
for i, line in enumerate(TAGLINE): label(draw, (101, 477 + 46 * i), line, 39, "#e8eef6")
label(draw, (102, 620), FOOTER, 27, "#b3bdca")

srgb = ImageCms.ImageCmsProfile(ImageCms.createProfile("sRGB")).tobytes()
banner.convert("RGB").save(OUTPUT, quality=92, optimize=True, subsampling=0, icc_profile=srgb)
print("wrote", OUTPUT)
