import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root = Path(r"C:\Users\avkj1\CardWarsProto")
layout_path = root / "build/data/card_pt_layout.json"
patch_dir = root / "build/data/card_pt_patches"
cache_dir = root / "build/data/img_cache"
preview_dir = Path(r"C:\Users\avkj1\.gemini\antigravity\brain\68f771a2-d89b-4124-80d2-847a5dc88463\scratch\clean_samples")

LAND_NAMES = {
    0: "Planícies Azuis",
    1: "Milharal",
    2: "Pântano Inútil",
    3: "Terras Arenosas",
    4: "Terras Gentis",
    5: "Terras Geladas",
    6: "Arco-Íris",
    7: "Planícies de Lava",
}

layout = json.loads(layout_path.read_text(encoding="utf-8"))
font_path = r"C:\Windows\Fonts\comicbd.ttf"
scale = 2
f_small = ImageFont.truetype(font_path, 23 * scale)
f_title_big = ImageFont.truetype(font_path, 35 * scale)
f_title_mid = ImageFont.truetype(font_path, 31 * scale)

baked = 0
for cid_str, entry in layout["cards"].items():
    if entry.get("tpl") != "landscape":
        continue
    lid = entry["landscapeId"]
    name_pt = LAND_NAMES.get(lid, "Terreno")
    patches = entry.get("patches") or []
    if not patches:
        continue
    p0 = patches[0]
    dx0, dy0, pw, ph = p0["dx"], p0["dy"], p0["w"], p0["h"]

    p_path = patch_dir / f"{cid_str}.png"
    patch_img = Image.open(p_path).convert("RGBA")

    # Render crisp 2x supersampled Portuguese text onto a transparent overlay matching (pw, ph)
    over2x = Image.new("RGBA", (pw * scale, ph * scale), (0, 0, 0, 0))
    draw = ImageDraw.Draw(over2x)

    # White ribbon "Terreno": matches "Landscape" position around x=32..240, y=533..560
    lx = (30 - dx0) * scale
    ly = (530 - dy0) * scale
    draw.text((lx, ly), "Terreno", font=f_small, fill=(24, 22, 18, 255))

    # Colored bottom band: outlined white Comic Sans text centered around x=240, y=572..626
    font_t = f_title_big if len(name_pt) <= 13 else f_title_mid
    bbox = draw.textbbox((0, 0), name_pt, font=font_t, stroke_width=4 * scale)
    tw = bbox[2] - bbox[0]
    th = bbox[3] - bbox[1]
    cx = (240 - dx0) * scale - tw / 2 - bbox[0]
    cy = (599 - dy0) * scale - th / 2 - bbox[1]
    draw.text(
        (cx, cy),
        name_pt,
        font=font_t,
        fill=(255, 255, 255, 255),
        stroke_width=3 * scale,
        stroke_fill=(20, 18, 16, 255),
    )

    over = over2x.resize((pw, ph), Image.Resampling.LANCZOS)
    # Composite over cleaned patch (non-zero alpha where text draws; keep underlying bg where cleaned)
    sub = patch_img.crop((0, p0["sy"], pw, p0["sy"] + ph))
    combined = Image.alpha_composite(sub, over)
    patch_img.paste(combined, (0, p0["sy"]))
    patch_img.save(p_path, optimize=True)
    entry["baked"] = True
    baked += 1

    if int(cid_str) in (1, 18):
        # Also save a visual composite over 1_clean / decoded scan for verification
        clean_p = preview_dir / f"{cid_str}_clean.png"
        if clean_p.exists():
            base = Image.open(clean_p).convert("RGBA")
            base.alpha_composite(combined, (dx0, dy0))
            base.save(preview_dir / f"{cid_str}_pt_baked.png")

layout_path.write_text(json.dumps(layout, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
print(f"Baked Portuguese text onto {baked} Landscape patches.")
