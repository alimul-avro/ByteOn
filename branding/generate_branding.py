"""
ByteOn - System Monitor
Deterministic Branding Asset Generator (SVG, PNG, Multi-Res ICO, Banner)
Tagline: Every Byte. Every Detail.
"""

from pathlib import Path
import struct
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
SVG_DIR = ROOT / "svg"
PNG_DIR = ROOT / "png"
ICO_DIR = ROOT / "ico"

for d in (SVG_DIR, PNG_DIR, ICO_DIR):
    d.mkdir(parents=True, exist_ok=True)

# Brand Palette
ELECTRIC_BLUE = (37, 99, 235, 255)      # #2563EB
CYAN = (6, 182, 212, 255)               # #06B6D4
CYAN_BRIGHT = (34, 211, 238, 255)       # #22D3EE
WHITE = (255, 255, 255, 255)            # #FFFFFF
GRAPHITE = (15, 23, 42, 255)            # #0F172A
GRAPHITE_TOP = (22, 33, 58, 255)        # #16213A
GRAPHITE_BORDER = (51, 65, 85, 255)     # #334155
SLATE_LIGHT = (248, 250, 252, 255)      # #F8FAFC
SLATE_BORDER = (203, 213, 225, 255)     # #CBD5E1


def s(val: float, scale: float) -> float:
    return val * scale


def lerp_color(c1, c2, t: float):
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(4))


def draw_rounded_badge(img: Image.Image, bg_top, bg_bot, border_col, size: int):
    """Draws a smooth vertical-gradient squircle/rounded-square badge."""
    pad = max(1.0, size * 0.04)
    radius = size * 0.22
    mask = Image.new("L", (size, size), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle([pad, pad, size - pad - 1, size - pad - 1], radius=radius, fill=255)

    grad = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad)
    for y in range(size):
        t = y / max(1, size - 1)
        col = lerp_color(bg_top, bg_bot, t)
        gd.line([(0, y), (size, y)], fill=col)

    img.paste(grad, (0, 0), mask)

    # Crisp subtle rim stroke
    bd = ImageDraw.Draw(img)
    stroke_w = max(1, int(round(size * 0.025)))
    bd.rounded_rectangle(
        [pad, pad, size - pad - 1, size - pad - 1],
        radius=radius,
        outline=border_col,
        width=stroke_w,
    )


def draw_byteon_mark(
    draw: ImageDraw.ImageDraw,
    size: int,
    variant: str = "primary",
    with_badge: bool = True,
):
    """
    Draws the ByteOn geometric 'B' + telemetry signal node inside a (0..size) canvas.
    Designed in a normalized 100x100 coordinate space so all resolutions align cleanly.
    """
    u = size / 100.0

    if variant == "primary":
        spine_col = CYAN_BRIGHT
        lobe_col = WHITE
        pulse_col = CYAN
        node_col = WHITE
        cut_col = GRAPHITE
    elif variant == "dark":
        spine_col = CYAN_BRIGHT
        lobe_col = WHITE
        pulse_col = ELECTRIC_BLUE
        node_col = CYAN_BRIGHT
        cut_col = (15, 23, 42, 255)
    elif variant == "light":
        spine_col = ELECTRIC_BLUE
        lobe_col = GRAPHITE
        pulse_col = CYAN
        node_col = ELECTRIC_BLUE
        cut_col = SLATE_LIGHT
    elif variant == "tray_dark":
        # Transparent badge for dark Windows taskbar: high-contrast bright mark
        spine_col = CYAN_BRIGHT
        lobe_col = WHITE
        pulse_col = CYAN_BRIGHT
        node_col = WHITE
        cut_col = (0, 0, 0, 0)
    elif variant == "tray_light":
        # Transparent badge for light Windows taskbar: deep graphite + electric blue
        spine_col = ELECTRIC_BLUE
        lobe_col = GRAPHITE
        pulse_col = ELECTRIC_BLUE
        node_col = CYAN
        cut_col = (0, 0, 0, 0)
    elif variant == "mono":
        spine_col = WHITE
        lobe_col = WHITE
        pulse_col = WHITE
        node_col = WHITE
        cut_col = (0, 0, 0, 0)
    else:
        raise ValueError(f"Unknown variant: {variant}")

    # Coordinates in 100x100 normalized space (with generous margin inside badge)
    if with_badge:
        x0 = 24.0
        y0 = 19.0
        w = 54.0
        h = 62.0
    else:
        # Fill more of the canvas for transparent tray icons (16x16 / 20x20 / 24x24)
        x0 = 14.0
        y0 = 10.0
        w = 72.0
        h = 80.0

    spine_w = w * 0.25
    gap = w * 0.06
    lobe_x0 = x0 + spine_w + gap
    top_right = x0 + w * 0.90
    bot_right = x0 + w
    mid_y = y0 + h * 0.48
    beam_h = h * 0.145
    chamfer = w * 0.16

    # 1. Left geometric vertical data spine (chamfered top-left and bottom-left)
    spine_poly = [
        (x0 + chamfer * 0.45, y0),
        (x0 + spine_w, y0),
        (x0 + spine_w, y0 + h),
        (x0 + chamfer * 0.45, y0 + h),
        (x0, y0 + h - chamfer * 0.45),
        (x0, y0 + chamfer * 0.45),
    ]
    draw.polygon([(p[0] * u, p[1] * u) for p in spine_poly], fill=spine_col)

    # 2. Upper B lobe outer polygon (angled telemetry geometry)
    upper_outer = [
        (lobe_x0, y0),
        (top_right - chamfer, y0),
        (top_right, y0 + chamfer),
        (top_right, mid_y - beam_h * 0.45 - chamfer * 0.65),
        (top_right - chamfer * 0.75, mid_y - beam_h * 0.10),
        (lobe_x0, mid_y - beam_h * 0.10),
    ]
    draw.polygon([(p[0] * u, p[1] * u) for p in upper_outer], fill=lobe_col)

    # Upper lobe inner aperture (cutout)
    in_pad_y = beam_h * 0.92
    in_pad_r = w * 0.18
    if with_badge:
        upper_inner = [
            (lobe_x0 + w * 0.03, y0 + in_pad_y),
            (top_right - in_pad_r, y0 + in_pad_y),
            (top_right - in_pad_r * 0.72, y0 + in_pad_y + (mid_y - y0 - in_pad_y * 1.45) * 0.35),
            (top_right - in_pad_r, mid_y - beam_h * 0.65),
            (lobe_x0 + w * 0.03, mid_y - beam_h * 0.65),
        ]
        draw.polygon([(p[0] * u, p[1] * u) for p in upper_inner], fill=cut_col)

    # 3. Lower B lobe outer polygon (clean symmetrical chamfered geometry)
    lower_outer = [
        (lobe_x0, mid_y + beam_h * 0.10),
        (bot_right - chamfer * 1.05, mid_y + beam_h * 0.10),
        (bot_right, mid_y + beam_h * 0.10 + chamfer * 1.05),
        (bot_right, y0 + h - chamfer),
        (bot_right - chamfer, y0 + h),
        (lobe_x0, y0 + h),
    ]
    draw.polygon([(p[0] * u, p[1] * u) for p in lower_outer], fill=lobe_col)

    if with_badge:
        lower_inner = [
            (lobe_x0 + w * 0.03, mid_y + beam_h * 0.68),
            (bot_right - in_pad_r, mid_y + beam_h * 0.68),
            (bot_right - in_pad_r * 0.72, y0 + h - in_pad_y - (y0 + h - mid_y - in_pad_y * 1.45) * 0.35),
            (bot_right - in_pad_r, y0 + h - in_pad_y),
            (lobe_x0 + w * 0.03, y0 + h - in_pad_y),
        ]
        draw.polygon([(p[0] * u, p[1] * u) for p in lower_inner], fill=cut_col)

    # 4. Central digital signal bar + telemetry node (crisp bridge across waist)
    sig_x0 = x0 + spine_w * 0.50
    sig_x1 = top_right - chamfer * 0.55
    sig_y0 = mid_y - beam_h * 0.36
    sig_y1 = mid_y + beam_h * 0.36
    draw.rounded_rectangle(
        [sig_x0 * u, sig_y0 * u, sig_x1 * u, sig_y1 * u],
        radius=beam_h * 0.34 * u,
        fill=pulse_col,
    )

    # Crisp terminal pulse diamond/circle neatly aligned at waist notch
    dot_r = w * 0.072
    dot_cx = sig_x1 + dot_r * 0.55
    dot_cy = mid_y
    draw.ellipse(
        [(dot_cx - dot_r) * u, (dot_cy - dot_r) * u, (dot_cx + dot_r) * u, (dot_cy + dot_r) * u],
        fill=node_col,
    )


def render_icon(size: int, variant: str = "primary", with_badge: bool = True) -> Image.Image:
    """Renders at 4x supersampling and downsamples cleanly with LANCZOS."""
    ss = max(4, 512 // max(16, size))
    hi_size = size * ss
    img = Image.new("RGBA", (hi_size, hi_size), (0, 0, 0, 0))

    if with_badge:
        if variant in ("primary", "dark"):
            draw_rounded_badge(img, GRAPHITE_TOP, GRAPHITE, GRAPHITE_BORDER, hi_size)
        elif variant == "light":
            draw_rounded_badge(img, WHITE, SLATE_LIGHT, SLATE_BORDER, hi_size)
        elif variant == "mono":
            draw_rounded_badge(img, (30, 41, 59, 255), (15, 23, 42, 255), (71, 85, 105, 255), hi_size)

    if not with_badge:
        # Use alpha mask subtraction so apertures are truly transparent!
        alpha_img = Image.new("RGBA", (hi_size, hi_size), (0, 0, 0, 0))
        ad = ImageDraw.Draw(alpha_img)
        draw_byteon_mark(ad, hi_size, variant=variant, with_badge=False)

        # Carve out inner lobe apertures as transparent
        u = hi_size / 100.0
        x0, y0, w, h = 14.0, 10.0, 72.0, 80.0
        spine_w = w * 0.25
        gap = w * 0.06
        lobe_x0 = x0 + spine_w + gap
        top_right = x0 + w * 0.90
        bot_right = x0 + w
        mid_y = y0 + h * 0.48
        beam_h = h * 0.145
        in_pad_y = beam_h * 0.95
        in_pad_r = w * 0.20

        cut_mask = Image.new("L", (hi_size, hi_size), 255)
        cmd = ImageDraw.Draw(cut_mask)
        upper_inner = [
            (lobe_x0 + w * 0.04, y0 + in_pad_y),
            (top_right - in_pad_r, y0 + in_pad_y),
            (top_right - in_pad_r * 0.72, y0 + in_pad_y + (mid_y - y0 - in_pad_y * 1.45) * 0.35),
            (top_right - in_pad_r, mid_y - beam_h * 0.65),
            (lobe_x0 + w * 0.04, mid_y - beam_h * 0.65),
        ]
        lower_inner = [
            (lobe_x0 + w * 0.04, mid_y + beam_h * 0.65),
            (bot_right - in_pad_r, mid_y + beam_h * 0.65),
            (bot_right - in_pad_r * 0.72, y0 + h - in_pad_y - (y0 + h - mid_y - in_pad_y * 1.45) * 0.35),
            (bot_right - in_pad_r, y0 + h - in_pad_y),
            (lobe_x0 + w * 0.04, y0 + h - in_pad_y),
        ]
        cmd.polygon([(p[0] * u, p[1] * u) for p in upper_inner], fill=0)
        cmd.polygon([(p[0] * u, p[1] * u) for p in lower_inner], fill=0)

        r, g, b, a = alpha_img.split()
        from PIL import ImageChops
        new_a = ImageChops.multiply(a, cut_mask)
        img = Image.merge("RGBA", (r, g, b, new_a))
    else:
        draw = ImageDraw.Draw(img)
        draw_byteon_mark(draw, hi_size, variant=variant, with_badge=True)

    if size != hi_size:
        img = img.resize((size, size), Image.Resampling.LANCZOS)
    return img


def save_multi_res_ico(path: Path, variant: str, with_badge: bool, sizes=(16, 20, 24, 32, 48, 64, 128, 256)):
    """Packs PNG-compressed multi-resolution Windows ICO properly."""
    import io
    images_bytes = []
    for sz in sizes:
        im = render_icon(sz, variant=variant, with_badge=with_badge)
        buf = io.BytesIO()
        im.save(buf, format="PNG")
        images_bytes.append((sz, buf.getvalue()))

    # ICONDIR header: reserved(2)=0, type(2)=1, count(2)
    header = struct.pack("<HHH", 0, 1, len(images_bytes))
    offset = 6 + 16 * len(images_bytes)
    entries = []
    for sz, data in images_bytes:
        w = 0 if sz >= 256 else sz
        h = 0 if sz >= 256 else sz
        entry = struct.pack("<BBBBHHII", w, h, 0, 0, 1, 32, len(data), offset)
        entries.append(entry)
        offset += len(data)

    with open(path, "wb") as f:
        f.write(header)
        for e in entries:
            f.write(e)
        for _, data in images_bytes:
            f.write(data)


def load_ui_font(size: int, bold: bool = True):
    candidates = [
        "C:/Windows/Fonts/segoeuib.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/seguisb.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for c in candidates:
        if Path(c).exists():
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def render_primary_lockup():
    """Renders 1024x320 transparent primary logo lockup (icon + ByteOn + Every Byte. Every Detail.)."""
    w, h = 1024, 320
    canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    icon = render_icon(240, variant="primary", with_badge=True)
    canvas.paste(icon, (40, 40), icon)

    draw = ImageDraw.Draw(canvas)
    title_font = load_ui_font(104, bold=True)
    sub_font = load_ui_font(34, bold=False)

    # Byte (white/dark? Transparent lockup uses dark graphite or white? Let's make a crisp dark-surface banner AND transparent lockup with Graphite + Electric Blue text)
    draw.text((316, 62), "Byte", font=title_font, fill=GRAPHITE)
    bbox = draw.textbbox((316, 62), "Byte", font=title_font)
    draw.text((bbox[2] + 2, 62), "On", font=title_font, fill=ELECTRIC_BLUE)
    draw.text((320, 188), "EVERY BYTE. EVERY DETAIL.", font=sub_font, fill=(71, 85, 105, 255))
    canvas.save(PNG_DIR / "byteon-logo-primary.png")

    # Dark-surface banner (1200x400)
    bw, bh = 1200, 400
    banner = Image.new("RGBA", (bw, bh), GRAPHITE)
    bd = ImageDraw.Draw(banner)
    for y in range(bh):
        t = y / bh
        bd.line([(0, y), (bw, y)], fill=lerp_color((15, 23, 42, 255), (23, 37, 84, 255), t * 0.55))

    # Subtle telemetry grid accent lines (alpha-composited so lines stay delicate)
    grid_overlay = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    go = ImageDraw.Draw(grid_overlay)
    for gx in range(0, bw, 60):
        go.line([(gx, 0), (gx, bh)], fill=(148, 163, 184, 22), width=1)
    for gy in range(0, bh, 60):
        go.line([(0, gy), (bw, gy)], fill=(148, 163, 184, 22), width=1)
    banner = Image.alpha_composite(banner, grid_overlay)
    bd = ImageDraw.Draw(banner)

    icon_b = render_icon(240, variant="primary", with_badge=True)
    banner.paste(icon_b, (90, 80), icon_b)
    bd.text((370, 90), "Byte", font=title_font, fill=WHITE)
    bbox2 = bd.textbbox((370, 90), "Byte", font=title_font)
    bd.text((bbox2[2] + 2, 90), "On", font=title_font, fill=CYAN_BRIGHT)
    bd.text((374, 240), "SYSTEM MONITOR  •  EVERY BYTE. EVERY DETAIL.", font=load_ui_font(26, bold=True), fill=(148, 163, 184, 255))
    banner.save(PNG_DIR / "byteon-banner-1200x400.png")


def write_svgs():
    icon_svg = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256">
  <defs>
    <linearGradient id="badgeGrad" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0%" stop-color="#16213A"/>
      <stop offset="100%" stop-color="#0F172A"/>
    </linearGradient>
    <linearGradient id="spineGrad" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0%" stop-color="#22D3EE"/>
      <stop offset="100%" stop-color="#2563EB"/>
    </linearGradient>
  </defs>
  <rect x="10" y="10" width="236" height="236" rx="54" fill="url(#badgeGrad)" stroke="#334155" stroke-width="6"/>
  <!-- Geometric Left Data Spine -->
  <polygon points="68,49 96,49 96,207 68,207 61,200 61,56" fill="url(#spineGrad)"/>
  <!-- Upper Lobe -->
  <path fill="#FFFFFF" fill-rule="evenodd" d="
    M104,49 L164,49 L186,71 L186,104 L173,121 L104,121 Z
    M108,71 L108,104 L154,104 L161,88 L154,71 Z"/>
  <!-- Lower Lobe -->
  <path fill="#FFFFFF" fill-rule="evenodd" d="
    M104,127 L180,127 L199,149 L199,185 L177,207 L104,207 Z
    M108,147 L108,185 L167,185 L174,166 L167,147 Z"/>
  <!-- Central Telemetry Signal Bar & Node -->
  <rect x="76" y="114" width="96" height="19" rx="9" fill="#06B6D4"/>
  <circle cx="177" cy="123.5" r="11" fill="#FFFFFF"/>
</svg>
"""
    (SVG_DIR / "byteon-icon.svg").write_text(icon_svg, encoding="utf-8")

    light_svg = icon_svg.replace('fill="url(#badgeGrad)" stroke="#334155"', 'fill="#F8FAFC" stroke="#CBD5E1"')
    light_svg = light_svg.replace('fill="#FFFFFF"', 'fill="#0F172A"')
    light_svg = light_svg.replace('fill="#06B6D4"', 'fill="#2563EB"')
    light_svg = light_svg.replace('<circle cx="177" cy="123.5" r="11" fill="#0F172A"/>', '<circle cx="177" cy="123.5" r="11" fill="#06B6D4"/>')
    (SVG_DIR / "byteon-icon-light.svg").write_text(light_svg, encoding="utf-8")

    dark_svg = icon_svg.replace('fill="url(#badgeGrad)"', 'fill="#090D16"')
    (SVG_DIR / "byteon-icon-dark.svg").write_text(dark_svg, encoding="utf-8")

    mono_svg = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256">
  <polygon points="68,49 96,49 96,207 68,207 61,200 61,56" fill="currentColor"/>
  <path fill="currentColor" fill-rule="evenodd" d="
    M104,49 L164,49 L186,71 L186,104 L173,121 L104,121 Z
    M108,71 L108,104 L154,104 L161,88 L154,71 Z"/>
  <path fill="currentColor" fill-rule="evenodd" d="
    M104,127 L180,127 L199,149 L199,185 L177,207 L104,207 Z
    M108,147 L108,185 L167,185 L174,166 L167,147 Z"/>
  <rect x="76" y="114" width="96" height="19" rx="9" fill="currentColor"/>
  <circle cx="177" cy="123.5" r="11" fill="currentColor"/>
</svg>
"""
    (SVG_DIR / "byteon-icon-monochrome.svg").write_text(mono_svg, encoding="utf-8")

    primary_lockup_svg = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 920 260" width="920" height="260">
  <defs>
    <linearGradient id="badgeGrad" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0%" stop-color="#16213A"/>
      <stop offset="100%" stop-color="#0F172A"/>
    </linearGradient>
    <linearGradient id="spineGrad" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0%" stop-color="#22D3EE"/>
      <stop offset="100%" stop-color="#2563EB"/>
    </linearGradient>
  </defs>
  <g transform="translate(10, 10) scale(0.9375)">
    <rect x="10" y="10" width="236" height="236" rx="54" fill="url(#badgeGrad)" stroke="#334155" stroke-width="6"/>
    <polygon points="68,49 96,49 96,207 68,207 61,200 61,56" fill="url(#spineGrad)"/>
    <path fill="#FFFFFF" fill-rule="evenodd" d="M104,49 L164,49 L186,71 L186,104 L173,121 L104,121 Z M108,71 L108,104 L154,104 L161,88 L154,71 Z"/>
    <path fill="#FFFFFF" fill-rule="evenodd" d="M104,127 L180,127 L199,149 L199,185 L177,207 L104,207 Z M108,147 L108,185 L167,185 L174,166 L167,147 Z"/>
    <rect x="76" y="114" width="96" height="19" rx="9" fill="#06B6D4"/>
    <circle cx="177" cy="123.5" r="11" fill="#FFFFFF"/>
  </g>
  <text x="285" y="142" font-family="Segoe UI, Arial, sans-serif" font-size="96" font-weight="700" fill="#0F172A">Byte<tspan fill="#2563EB">On</tspan></text>
  <text x="289" y="196" font-family="Segoe UI, Arial, sans-serif" font-size="26" font-weight="600" letter-spacing="4" fill="#475569">EVERY BYTE. EVERY DETAIL.</text>
</svg>
"""
    (SVG_DIR / "byteon-logo-primary.svg").write_text(primary_lockup_svg, encoding="utf-8")


def main():
    write_svgs()
    for sz in (16, 20, 24, 32, 48, 64, 128, 256, 512):
        render_icon(sz, variant="primary", with_badge=True).save(PNG_DIR / f"byteon-icon-{sz}.png")
    render_icon(256, variant="light", with_badge=True).save(PNG_DIR / "byteon-icon-light-256.png")
    render_icon(256, variant="dark", with_badge=True).save(PNG_DIR / "byteon-icon-dark-256.png")
    render_icon(256, variant="mono", with_badge=False).save(PNG_DIR / "byteon-icon-mono-256.png")
    render_primary_lockup()

    save_multi_res_ico(ICO_DIR / "byteon.ico", variant="primary", with_badge=True)
    save_multi_res_ico(ICO_DIR / "byteon-tray-dark.ico", variant="tray_dark", with_badge=False, sizes=(16, 20, 24, 32, 48))
    save_multi_res_ico(ICO_DIR / "byteon-tray-light.ico", variant="tray_light", with_badge=False, sizes=(16, 20, 24, 32, 48))
    save_multi_res_ico(ICO_DIR / "byteon-taskbar.ico", variant="primary", with_badge=True, sizes=(16, 20, 24, 32, 48))
    save_multi_res_ico(ICO_DIR / "byteon-installer.ico", variant="primary", with_badge=True)
    print("ByteOn branding assets generated successfully.")


if __name__ == "__main__":
    main()
