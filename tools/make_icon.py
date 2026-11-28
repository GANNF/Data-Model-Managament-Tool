from pathlib import Path
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent.parent / "resources"
OUT.mkdir(exist_ok=True)
S = 512
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)

# Rounded square with a blue diagonal gradient.
mask = Image.new("L", (S, S), 0)
md = ImageDraw.Draw(mask)
md.rounded_rectangle((24, 24, S - 24, S - 24), radius=112, fill=255)
grad = Image.new("RGBA", (S, S))
gd = ImageDraw.Draw(grad)
for y in range(S):
    t = y / (S - 1)
    r = int(94 + (47 - 94) * t)
    g = int(124 + (77 - 124) * t)
    b = int(245 + (208 - 245) * t)
    gd.line([(0, y), (S, y)], fill=(r, g, b, 255))
img = Image.composite(grad, img, mask)
d = ImageDraw.Draw(img)

# Soft inner highlight.
d.rounded_rectangle((44, 44, S - 44, S - 44), radius=94, outline=(255, 255, 255, 36), width=4)

# White database cylinder.
cx = S // 2
top = 138
w = 272
h = 92
left = cx - w // 2
right = cx + w // 2
white = (255, 255, 255, 255)
d.ellipse((left, top, right, top + h), outline=white, width=18)
d.arc((left, top + 58, right, top + 58 + h), start=0, end=180, fill=white, width=18)
d.line((left + 1, top + h // 2, left + 1, top + 214), fill=white, width=18)
d.line((right - 1, top + h // 2, right - 1, top + 214), fill=white, width=18)
d.arc((left, top + 118, right, top + 118 + h), start=0, end=180, fill=white, width=18)
d.arc((left, top + 214, right, top + 214 + h), start=0, end=180, fill=white, width=18)
d.line((left + 1, top + h // 2, left + 1, top + 256), fill=white, width=18)
d.line((right - 1, top + h // 2, right - 1, top + 256), fill=white, width=18)
d.arc((left, top + 160, right, top + 160 + h), start=0, end=180, fill=white, width=18)

# Accent dot in the cylinder.
d.ellipse((cx - 16, top + 188, cx + 16, top + 220), fill=(255, 255, 255, 230))

img.save(OUT / "app.ico", format="ICO", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
img.resize((256, 256), Image.LANCZOS).save(OUT / "app-256.png")
print("icon written")
