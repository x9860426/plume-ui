#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
make_icons_svg.py — 4 个项目文件夹图标的纯矢量（SVG）版本生成脚本。

与 make_icons.py 的栅格版同一套设计（同一配色 / 同一几何 / 简约羽毛），
但全部用 SVG 路径、渐变、蒙版、滤镜描述，可任意放大不糊，也可直接导入矢量软件改。

依赖：Python 3 + Pillow（拼预览图）、fontTools（把「AI」转成路径，可选，缺了退回 <text>）。
渲染预览另需本机 Microsoft Edge（无头模式截图 SVG，跑完即退）。

用法：
    python make_icons_svg.py             # 只生成 out/svg/{a,b}/*.svg
    python make_icons_svg.py --render    # 生成 SVG 并用无头 Edge 渲染 512px PNG 预览 + 拼图
"""
from __future__ import annotations

import argparse
import math
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import make_icons as base

HERE = Path(__file__).resolve().parent
SVG_OUT = HERE / "out" / "svg"
PREVIEW = HERE / "预览" / "矢量图"
SHEET_DIR = HERE / "预览"

ORDER = base.ORDER
PROJECTS = base.PROJECTS


# --------------------------------------------------------------------------- #
# 小工具
# --------------------------------------------------------------------------- #
def n(v: float) -> str:
    """数字 → 紧凑字符串（最多两位小数）。"""
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def rgb_hex(c) -> str:
    return "#%02X%02X%02X" % tuple(c)


def pts_str(seq) -> str:
    return " ".join(f"{n(x)},{n(y)}" for x, y in seq)


# --------------------------------------------------------------------------- #
# 四个徽记（蒙版内部内容：黑底由外层统一铺，这里只画白/灰形状和黑色镂空）
# --------------------------------------------------------------------------- #
def _feather_geometry():
    """与 make_icons.glyph_feather 完全相同的几何（设计网格 256 坐标）。"""
    p0 = (93.0, 197.0)
    dvec = (93.0, -101.0)
    nx, ny = 0.735, 0.678
    b = 8.0 / 0.75
    p1 = (p0[0] + dvec[0] / 3 + b * nx, p0[1] + dvec[1] / 3 + b * ny)
    p2 = (p0[0] + 2 * dvec[0] / 3 + b * nx, p0[1] + 2 * dvec[1] / 3 + b * ny)
    p3 = (p0[0] + dvec[0], p0[1] + dvec[1])

    def bez(t: float):
        mt = 1.0 - t
        return (
            mt ** 3 * p0[0] + 3 * mt * mt * t * p1[0] + 3 * mt * t * t * p2[0] + t ** 3 * p3[0],
            mt ** 3 * p0[1] + 3 * mt * mt * t * p1[1] + 3 * mt * t * t * p2[1] + t ** 3 * p3[1],
        )

    def dbez(t: float):
        mt = 1.0 - t
        x = 3 * mt * mt * (p1[0] - p0[0]) + 6 * mt * t * (p2[0] - p1[0]) + 3 * t * t * (p3[0] - p2[0])
        y = 3 * mt * mt * (p1[1] - p0[1]) + 6 * mt * t * (p2[1] - p1[1]) + 3 * t * t * (p3[1] - p2[1])
        return x, y

    def frame(t: float):
        x, y = bez(t)
        dx, dy = dbez(t)
        ln = math.hypot(dx, dy)
        return (x, y), (-dy / ln, dx / ln)

    def half_width(t: float, side: int) -> float:
        t = max(0.0, min(1.0, t))
        wmax = 31.0 if side > 0 else 24.0
        return wmax * math.sin(math.pi * (t ** 0.82))

    ts = [i / 96.0 for i in range(97)]
    plus, minus = [], []
    for t in ts:
        (x, y), (nnx, nny) = frame(t)
        wp, wm = half_width(t, 1), half_width(t, -1)
        plus.append((x + nnx * wp, y + nny * wp))
        minus.append((x - nnx * wm, y - nny * wm))
    poly = plus + minus[::-1]

    shaft = [bez(0.10 + i * 0.012) for i in range(70)]

    t = 0.76
    (cx_, cy_), (nnx, nny) = frame(t)
    w_at = half_width(t, 1)
    p_out = (cx_ + nnx * (w_at + 0.04 * 31.0), cy_ + nny * (w_at + 0.04 * 31.0))
    t2 = min(1.0, t + 0.055)
    (cx2, cy2), (n2x, n2y) = frame(t2)
    w2 = half_width(t2, 1)
    p_in = (cx2 + n2x * 0.20 * w2, cy2 + n2y * 0.20 * w2)

    (x0, y0), (tg0x, tg0y) = frame(0.0)
    stem_start = (x0 - tg0x * 23.0, y0 - tg0y * 23.0)
    stem = [stem_start] + [bez(v) for v in (0.03, 0.08, 0.14)]
    return poly, shaft, p_out, p_in, stem, stem_start


def glyph_feather_svg() -> str:
    poly, shaft, p_out, p_in, stem, stem_start = _feather_geometry()
    d = "M " + " L ".join(f"{n(x)} {n(y)}" for x, y in poly) + " Z"
    return (
        f'<path d="{d}" fill="#ffffff"/>'
        f'<polyline points="{pts_str(shaft)}" fill="none" stroke="#000000" stroke-width="4" '
        f'stroke-linecap="round" stroke-linejoin="round"/>'
        f'<line x1="{n(p_out[0])}" y1="{n(p_out[1])}" x2="{n(p_in[0])}" y2="{n(p_in[1])}" '
        f'stroke="#000000" stroke-width="4" stroke-linecap="round"/>'
        f'<polyline points="{pts_str(stem)}" fill="none" stroke="#ffffff" stroke-width="7" '
        f'stroke-linecap="round" stroke-linejoin="round"/>'
        f'<circle cx="{n(stem_start[0])}" cy="{n(stem_start[1])}" r="3.5" fill="#ffffff"/>'
    )


def glyph_cube_svg() -> str:
    cx, cy = 128.0, 156.0
    s = 63.0
    a = s * math.cos(math.radians(30))
    T = (cx, cy - s)
    UR = (cx + a, cy - s / 2)
    LR = (cx + a, cy + s / 2)
    B = (cx, cy + s)
    LL = (cx - a, cy + s / 2)
    UL = (cx - a, cy - s / 2)
    C = (cx, cy)
    return (
        f'<polygon points="{pts_str([T, UR, C, UL])}" fill="#ffffff"/>'
        f'<polygon points="{pts_str([UL, C, B, LL])}" fill="#cdcdcd"/>'
        f'<polygon points="{pts_str([C, UR, LR, B])}" fill="#828282"/>'
        f'<line x1="{n(C[0])}" y1="{n(C[1])}" x2="{n(UL[0])}" y2="{n(UL[1])}" stroke="#000000" stroke-width="3"/>'
        f'<line x1="{n(C[0])}" y1="{n(C[1])}" x2="{n(UR[0])}" y2="{n(UR[1])}" stroke="#000000" stroke-width="3"/>'
        f'<line x1="{n(C[0])}" y1="{n(C[1])}" x2="{n(B[0])}" y2="{n(B[1])}" stroke="#000000" stroke-width="3"/>'
    )


_AI_PATH_CACHE = None


def _ai_path_d():
    """把 Segoe UI Bold 的「AI」转成矢量路径（与栅格版同样的字号 56、同样的包围盒居中）。"""
    global _AI_PATH_CACHE
    if _AI_PATH_CACHE is not None:
        return _AI_PATH_CACHE
    try:
        from fontTools.ttLib import TTFont
        from fontTools.pens.boundsPen import BoundsPen
        from fontTools.pens.svgPathPen import SVGPathPen
        from fontTools.pens.transformPen import TransformPen
    except Exception:
        _AI_PATH_CACHE = ""
        return ""
    font = TTFont(base.FONT_LATIN_BOLD)
    gs = font.getGlyphSet()
    cmap = font.getBestCmap()
    upm = font["head"].unitsPerEm
    size = 56.0
    sc = size / upm
    hmtx = font["hmtx"]
    cursor = 0.0
    placed = []
    for ch in "AI":
        name = cmap[ord(ch)]
        placed.append((name, cursor))
        cursor += hmtx[name][0] * sc
    bx0 = by0 = 1e9
    bx1 = by1 = -1e9
    for name, dx in placed:
        bp = BoundsPen(gs)
        gs[name].draw(TransformPen(bp, (sc, 0, 0, -sc, dx, 0)))
        b = bp.bounds
        bx0, by0 = min(bx0, b[0]), min(by0, b[1])
        bx1, by1 = max(bx1, b[2]), max(by1, b[3])
    tx = 128.0 - (bx0 + bx1) / 2.0
    ty = 154.8 - (by0 + by1) / 2.0
    sp = SVGPathPen(gs, ntos=n)
    for name, dx in placed:
        gs[name].draw(TransformPen(sp, (sc, 0, 0, -sc, tx + dx, ty)))
    _AI_PATH_CACHE = sp.getCommands()
    font.close()
    return _AI_PATH_CACHE


def glyph_chip_svg() -> str:
    cx, cy, half = 128.0, 156.0, 44.0
    parts = []
    for o in (-25.0, 0.0, 25.0):
        segs = (
            ((cx + o, cy - half + 2), (cx + o, cy - half - 15)),
            ((cx + o, cy + half - 2), (cx + o, cy + half + 15)),
            ((cx - half + 2, cy + o), (cx - half - 15, cy + o)),
            ((cx + half - 2, cy + o), (cx + half + 15, cy + o)),
        )
        for (x1, y1), (x2, y2) in segs:
            parts.append(
                f'<line x1="{n(x1)}" y1="{n(y1)}" x2="{n(x2)}" y2="{n(y2)}" '
                f'stroke="#ffffff" stroke-width="8.5" stroke-linecap="round"/>'
            )
    parts.append(
        f'<rect x="{n(cx - half)}" y="{n(cy - half)}" width="{n(2 * half)}" height="{n(2 * half)}" '
        f'rx="19" fill="#ffffff"/>'
    )
    d = _ai_path_d()
    if d:
        parts.append(f'<path d="{d}" fill="#000000"/>')
    else:
        parts.append(
            '<text x="128" y="174.8" text-anchor="middle" font-family="Segoe UI, Arial, sans-serif" '
            'font-weight="700" font-size="56" fill="#000000">AI</text>'
        )
    return "".join(parts)


def glyph_m_svg() -> str:
    pts = [
        (78, 204), (78, 104), (101.5, 104), (128, 146), (154.5, 104), (178, 104),
        (178, 204), (155, 204), (155, 150), (128, 192), (101, 150), (101, 204),
    ]
    d = "M " + " L ".join(f"{n(x)} {n(y)}" for x, y in pts) + " Z"
    return f'<path d="{d}" fill="#ffffff"/>'


_BIRD_CACHE = None


def glyph_bird_svg() -> str:
    """Plume-UI：直接嵌入引擎图标库的 鸟.png（归一化为白色 RGB + 原 alpha 的 PNG，data URI）
    放在设计网格基准中心 (128,156)；方案 B 的放大居中由外层 transform 完成。"""
    global _BIRD_CACHE
    if _BIRD_CACHE is None:
        import base64
        import io
        from PIL import Image as PILImage

        src = PILImage.open(base.BIRD_PNG).convert("RGBA")
        a = src.getchannel("A")
        a = a.crop(a.getbbox())
        white = PILImage.new("L", a.size, 255)
        rgba = PILImage.merge("RGBA", (white, white, white, a))
        buf = io.BytesIO()
        rgba.save(buf, format="PNG", optimize=True)
        w = float(base.BIRD_WIDTH)
        h = w * a.height / a.width
        x = 128.0 - w / 2.0
        y = 156.0 - h / 2.0
        _BIRD_CACHE = (base64.b64encode(buf.getvalue()).decode("ascii"), x, y, w, h)
    b64, x, y, w, h = _BIRD_CACHE
    return (
        f'<image x="{n(x)}" y="{n(y)}" width="{n(w)}" height="{n(h)}" '
        f'href="data:image/png;base64,{b64}"/>'
    )


GLYPH_SVG = {
    "feather": glyph_feather_svg,
    "cube": glyph_cube_svg,
    "chip": glyph_chip_svg,
    "m": glyph_m_svg,
    "bird": glyph_bird_svg,
}


# --------------------------------------------------------------------------- #
# 整枚图标 SVG
# --------------------------------------------------------------------------- #
def build_svg(sk: str, meta: dict) -> str:
    top = base.hex_rgb(meta["top"])
    bottom = base.hex_rgb(meta["bottom"])
    back = base.hex_rgb(meta["back"])
    back_top = base.mix(back, (255, 255, 255), 0.20)
    glyph_inner = GLYPH_SVG[meta["glyph"]]()

    if sk == "a":
        grads = f'''
    <linearGradient id="gBack" gradientUnits="userSpaceOnUse" x1="0" y1="28" x2="0" y2="232">
      <stop offset="0" stop-color="{rgb_hex(back_top)}"/><stop offset="1" stop-color="{rgb_hex(back)}"/>
    </linearGradient>
    <linearGradient id="gFront" gradientUnits="userSpaceOnUse" x1="0" y1="80" x2="0" y2="234">
      <stop offset="0" stop-color="{rgb_hex(top)}"/><stop offset="1" stop-color="{rgb_hex(bottom)}"/>
    </linearGradient>
    <linearGradient id="gGloss" gradientUnits="userSpaceOnUse" x1="0" y1="80" x2="0" y2="{n(80 + (234 - 80) * 0.20)}">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0.30"/><stop offset="1" stop-color="#ffffff" stop-opacity="0"/>
    </linearGradient>'''
        body = '''
  <g filter="url(#iconShadow)">
    <rect x="18" y="28" width="104" height="64" rx="18" fill="url(#gBack)"/>
    <rect x="18" y="50" width="220" height="182" rx="24" fill="url(#gBack)"/>
    <rect x="14" y="80" width="228" height="154" rx="26" fill="url(#gFront)"/>
    <rect x="14" y="80" width="228" height="154" rx="26" fill="url(#gGloss)"/>
    <g filter="url(#glyphShadow)"><g mask="url(#glyphMask)"><rect x="0" y="0" width="256" height="256" fill="#ffffff"/></g></g>
  </g>'''
    else:
        grads = f'''
    <linearGradient id="gTile" gradientUnits="userSpaceOnUse" x1="0" y1="22" x2="0" y2="234">
      <stop offset="0" stop-color="{rgb_hex(top)}"/><stop offset="1" stop-color="{rgb_hex(bottom)}"/>
    </linearGradient>
    <linearGradient id="gTileGloss" gradientUnits="userSpaceOnUse" x1="0" y1="22" x2="0" y2="{n(22 + (234 - 22) * 0.42)}">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0.26"/><stop offset="1" stop-color="#ffffff" stop-opacity="0"/>
    </linearGradient>'''
        body = '''
  <g filter="url(#iconShadow)">
    <rect x="22" y="22" width="212" height="212" rx="50" fill="url(#gTile)"/>
    <rect x="22" y="22" width="212" height="212" rx="50" fill="url(#gTileGloss)"/>
    <rect x="26.5" y="26.5" width="203" height="203" rx="45.5" fill="none" stroke="#ffffff" stroke-opacity="0.30" stroke-width="2.2"/>
    <g transform="translate(128 127) scale(1.22) translate(-128 -156)">
      <g filter="url(#glyphShadow)"><g mask="url(#glyphMask)"><rect x="0" y="0" width="256" height="256" fill="#ffffff"/></g></g>
    </g>
  </g>'''

    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 256 256">
  <title>{meta["label"]} 图标（矢量）</title>
  <defs>
    <filter id="iconShadow" x="-15%" y="-15%" width="130%" height="135%"><feDropShadow dx="0" dy="3.2" stdDeviation="4.5" flood-color="#000000" flood-opacity="0.34"/></filter>
    <filter id="glyphShadow" x="-25%" y="-25%" width="150%" height="150%"><feDropShadow dx="0" dy="1.6" stdDeviation="1.8" flood-color="#000000" flood-opacity="0.30"/></filter>
    <mask id="glyphMask" maskUnits="userSpaceOnUse" x="0" y="0" width="256" height="256" style="mask-type:luminance">
      <rect x="0" y="0" width="256" height="256" fill="#000000"/>
      {glyph_inner}
    </mask>{grads}
  </defs>{body}
</svg>
'''


def generate():
    for sk in ("a", "b"):
        out = SVG_OUT / sk
        out.mkdir(parents=True, exist_ok=True)
        for key in ORDER:
            meta = PROJECTS[key]
            p = out / f"{meta['ico']}.svg"
            p.write_text(build_svg(sk, meta), encoding="utf-8")
            print(f"[svg] {p}  ({p.stat().st_size} bytes)")


# --------------------------------------------------------------------------- #
# 无头 Edge 渲染 + 预览拼图
# --------------------------------------------------------------------------- #
def _find_edge():
    for p in (
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    ):
        if Path(p).exists():
            return p
    return None


def render_pngs(renders: dict):
    edge = _find_edge()
    if edge is None:
        raise SystemExit("找不到 Microsoft Edge，无法渲染 SVG 预览")
    PREVIEW.mkdir(parents=True, exist_ok=True)
    profile = tempfile.mkdtemp(prefix="edgeshot_")
    try:
        for sk in ("a", "b"):
            style_name = base.STYLES[sk][0]
            for key in ORDER:
                meta = PROJECTS[key]
                svg = (SVG_OUT / sk / f"{meta['ico']}.svg").resolve()
                png = (PREVIEW / f"{style_name}_{meta['label']}.png").resolve()
                if png.exists():
                    png.unlink()
                # 用零边距 HTML 包一层再截图：Edge headless 的窗口高度含约 93px 浏览器框，
                # 所以给 512×605 的窗口，再把左上 512×512 裁出来。
                wrap = svg.with_suffix(".wrap.html")
                wrap.write_text(
                    "<!doctype html><meta charset='utf-8'>"
                    "<style>html,body{margin:0;padding:0;background:transparent}"
                    "img{display:block;width:512px;height:512px}</style>"
                    f"<img src=\"{svg.name}\">",
                    encoding="utf-8",
                )
                args = [
                    edge, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run",
                    "--default-background-color=00000000", f"--user-data-dir={profile}",
                    f"--screenshot={png}", "--window-size=512,605", "--force-device-scale-factor=1",
                    wrap.as_uri(),
                ]
                subprocess.run(args, timeout=90, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                wrap.unlink(missing_ok=True)
                if not png.exists():
                    raise RuntimeError(f"渲染失败：{svg}")
                shot = Image.open(png)
                if shot.size != (512, 512):
                    cropped = shot.crop((0, 0, 512, 512))
                    shot.close()
                    cropped.save(png)
                    cropped.close()
                else:
                    shot.close()
                renders[(sk, key)] = png
                print(f"[render] {png}")
    finally:
        shutil.rmtree(profile, ignore_errors=True)


def _sizes(png_path: Path):
    im = Image.open(png_path).convert("RGBA")
    res = {"full": im}
    for sz in (256, 128, 64, 48, 32, 16):
        res[sz] = im.resize((sz, sz), Image.LANCZOS)
    return res


def _sheet_single(sk: str, renders: dict):
    style_name = base.STYLES[sk][0]
    W, H = 1280, 850
    BG, FG, SUB, LINE = (27, 28, 31), (242, 242, 245), (154, 155, 164), (58, 59, 66)
    sheet = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(sheet)
    f_title = base._font(base.FONT_CN_BOLD, 28)
    f_sub = base._font(base.FONT_CN, 15)
    f_name = base._font(base.FONT_LATIN_BOLD, 21)
    f_desc = base._font(base.FONT_CN, 15)
    f_sec = base._font(base.FONT_CN_BOLD, 15)
    f_tiny = base._font(base.FONT_CN, 12)
    f_row = base._font(base.FONT_CN, 18)

    head = "方案 A · 彩色文件夹造型" if sk == "a" else "方案 B · 圆角方块 App 图标造型"
    d.text((48, 24), "矢量图版（SVG 渲染）· " + head, font=f_title, fill=FG)
    d.text((48, 68), "由 out/svg 下的 .svg 经无头 Edge 渲染：上排 176px · 中排 64 / 48 / 32 / 16 实际像素 · 下排资源管理器 44px 列表模拟（深色 / 浅色）",
           font=f_sub, fill=SUB)

    col_w = (W - 96) / 4.0
    centers = [round(48 + col_w * (i + 0.5)) for i in range(4)]

    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes(renders[(sk, key)])
        big = sizes[256].resize((176, 176), Image.LANCZOS)
        cx = centers[i]
        sheet.paste(big, (cx - 88, 102), big)
        d.text((cx, 300), meta["label"], font=f_name, fill=FG, anchor="mm")
        d.text((cx, 326), meta["title"], font=f_desc, fill=SUB, anchor="mm")

    d.line([(48, 352), (W - 48, 352)], fill=LINE, width=1)
    d.text((48, 366), "实际像素尺寸（从左到右：64 · 48 · 32 · 16 px）", font=f_sec, fill=SUB)
    row_bottom = 490
    for i, key in enumerate(ORDER):
        sizes = _sizes(renders[(sk, key)])
        cx = centers[i]
        grp = [64, 48, 32, 16]
        gap = 16
        total = sum(grp) + gap * (len(grp) - 1)
        x = cx - total // 2
        for sz in grp:
            im = sizes[sz]
            sheet.paste(im, (x, row_bottom - sz), im)
            d.text((x + sz / 2, row_bottom + 12), str(sz), font=f_tiny, fill=SUB, anchor="mm")
            x += sz + gap

    d.line([(48, 520), (W - 48, 520)], fill=LINE, width=1)
    d.text((48, 534), "模拟资源管理器列表（图标 44 px）", font=f_sec, fill=SUB)

    d.rounded_rectangle((48, 564, 632, 822), radius=10, fill=(32, 33, 36), outline=(60, 61, 68), width=1)
    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes(renders[(sk, key)])
        im = sizes[48].resize((44, 44), Image.LANCZOS)
        y = 576 + i * 60
        sheet.paste(im, (72, y), im)
        d.text((132, y + 22), meta["label"], font=f_row, fill=(236, 236, 240), anchor="lm")

    d.rounded_rectangle((648, 564, 1232, 822), radius=10, fill=(243, 243, 246), outline=(214, 214, 220), width=1)
    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes(renders[(sk, key)])
        im = sizes[48].resize((44, 44), Image.LANCZOS)
        y = 576 + i * 60
        sheet.paste(im, (672, y), im)
        d.text((732, y + 22), meta["label"], font=f_row, fill=(30, 30, 34), anchor="lm")

    path = SHEET_DIR / f"矢量{style_name}.png"
    sheet.save(path)
    print(f"[preview] {path}")


def _sheet_compare(renders: dict):
    W, H = 1280, 560
    BG, FG, SUB = (24, 25, 28), (242, 242, 245), (154, 155, 164)
    sheet = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(sheet)
    f_title = base._font(base.FONT_CN_BOLD, 26)
    f_rowlab = base._font(base.FONT_CN_BOLD, 19)
    f_latin = base._font(base.FONT_LATIN_BOLD, 18)
    f_sub = base._font(base.FONT_CN, 14)

    d.text((48, 24), "矢量图（SVG 渲染）· 两种风格对比", font=f_title, fill=FG)
    for r, sk in enumerate(("a", "b")):
        y0 = (92, 328)[r]
        d.text((48, y0 + 46), f"方案 {'A' if sk == 'a' else 'B'}", font=f_rowlab, fill=FG)
        d.text((48, y0 + 78), "彩色文件夹造型" if sk == "a" else "圆角方块造型", font=f_sub, fill=SUB)
        for i, key in enumerate(ORDER):
            meta = PROJECTS[key]
            sizes = _sizes(renders[(sk, key)])
            im = sizes[256].resize((128, 128), Image.LANCZOS)
            cx = 300 + i * 250
            sheet.paste(im, (cx, y0), im)
            d.text((cx + 64, y0 + 142), meta["label"], font=f_latin, fill=SUB, anchor="mm")

    path = SHEET_DIR / "矢量图对比.png"
    sheet.save(path)
    print(f"[preview] {path}")


# --------------------------------------------------------------------------- #
def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass
    ap = argparse.ArgumentParser(description="生成 4 个项目图标的 SVG 矢量版")
    ap.add_argument("--render", action="store_true", help="生成 SVG 后渲染 512px PNG 预览并拼对比图")
    ap.add_argument("--only-render", action="store_true", help="不重新生成 SVG，只渲染现有 SVG")
    args = ap.parse_args()
    if not args.only_render:
        generate()
    if args.render or args.only_render:
        renders = {}
        render_pngs(renders)
        for sk in ("a", "b"):
            _sheet_single(sk, renders)
        _sheet_compare(renders)


if __name__ == "__main__":
    main()