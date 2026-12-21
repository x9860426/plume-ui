#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
make_icons.py — 为 F 盘 4 个项目用脚本程序化生成多尺寸文件夹图标（.ico）。

依赖：Python 3 + Pillow（仅此一项）。

用法：
    python make_icons.py                # 生成 方案A / 方案B 的 .ico、256px 预览图 和 预览对比图
    python make_icons.py --style a      # 只生成方案 A（b 同理）
    python make_icons.py --apply a      # 把方案 A 应用到 F 盘 4 个项目
                                        # （复制 folder-icon.ico、写 desktop.ini、改属性、刷新图标缓存）
    python make_icons.py --apply b      # 同上，应用方案 B

设计说明（全部用 Pillow 画出来，不依赖任何图片素材）：
    设计网格 256×256，内部 4 倍超采样（1024×1024）绘制，再 LANCZOS 缩到
    256 / 128 / 64 / 48 / 32 / 24 / 16，打进同一个 .ico（PNG 压缩条目）。

    项目        主色      徽记        含义
    0-AIStation 蓝    #2563EB  AI 芯片     「AI」
    0-minixlu   橙    #EA580C  几何字母 M    mini(xlu)
    0-Plume-UI  紫    #7C3AED  羽毛         Plume = 羽毛
    0-Vastbox   绿    #10B981  等距方块     体素 / 沙盒

    方案 A：彩色文件夹造型（背板 + 左上标签 + 前面板 + 白色徽记）
    方案 B：圆角方块 App 图标造型（渐变 + 高光 + 内描边 + 白色徽记）
"""

from __future__ import annotations

import argparse
import ctypes
import io
import math
import struct
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont, ImageOps

# --------------------------------------------------------------------------- #
# 基本常量
# --------------------------------------------------------------------------- #
S = 4                     # 超采样倍数（设计网格 256 → 画布 1024）
N = 256 * S               # 画布边长（像素）
BASE_CX, BASE_CY = 128.0, 156.0   # 徽记绘制时的基准中心（设计网格坐标）

HERE = Path(__file__).resolve().parent
OUT_DIR = HERE / "out"
PREVIEW_DIR = HERE / "预览"

FONT_CN = r"C:\Windows\Fonts\msyh.ttc"
FONT_CN_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"
FONT_LATIN_BOLD = r"C:\Windows\Fonts\segoeuib.ttf"

# Plume-UI 的徽记直接取引擎图标库里的 鸟.png（白色实心、透明底、256×256）
BIRD_PNG = Path(r"F:\0-Plume-UI\Plume-UI+\0-Release\assets\images\icons\white\鸟.png")
BIRD_WIDTH = 124.0        # 徽记在设计网格(256)里的目标宽度

ICO_SIZES = (256, 128, 64, 48, 32, 24, 16)

# 顺序与用户在资源管理器截图里的顺序一致
ORDER = ["aistation", "minixlu", "plume-ui", "vastbox"]

PROJECTS = {
    "aistation": dict(
        root=r"F:\0-AIStation", label="0-AIStation", ico="aistation",
        title="蓝 · AI 芯片", top="#66A6FF", bottom="#2563EB", back="#1B46B8",
        glyph="chip",
    ),
    "minixlu": dict(
        root=r"F:\0-minixlu", label="0-minixlu", ico="minixlu",
        title="橙 · 字母 M", top="#FFB65E", bottom="#EA580C", back="#B34208",
        glyph="m",
    ),
    "plume-ui": dict(
        root=r"F:\0-Plume-UI", label="0-Plume-UI", ico="plume-ui",
        title="紫 · 鸟.png 徽记", top="#C89BFF", bottom="#7C3AED", back="#5A20B8",
        glyph="bird",
    ),
    "vastbox": dict(
        root=r"F:\0-Vastbox", label="0-Vastbox", ico="vastbox",
        title="绿 · 体素方块", top="#5FE6A8", bottom="#10B981", back="#047A5A",
        glyph="cube",
    ),
}


# --------------------------------------------------------------------------- #
# 颜色 / 蒙版 / 渐变 小工具
# --------------------------------------------------------------------------- #
def hex_rgb(h: str) -> tuple[int, int, int]:
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))  # type: ignore[return-value]


def mix(c1: tuple[int, int, int], c2: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    return tuple(round(a + (b - a) * t) for a, b in zip(c1, c2))  # type: ignore[return-value]


def rrect_mask(box, radius: float) -> Image.Image:
    """全画布 L 蒙版：圆角矩形。box / radius 用 256 设计网格坐标。"""
    m = Image.new("L", (N, N), 0)
    ImageDraw.Draw(m).rounded_rectangle(
        tuple(round(v * S) for v in box), radius=round(radius * S), fill=255
    )
    return m


def full_vgrad(top: tuple[int, int, int], bottom: tuple[int, int, int]) -> Image.Image:
    """全画布竖向渐变（上 top → 下 bottom），RGB。"""
    g = Image.linear_gradient("L").resize((N, N), Image.BILINEAR)  # 上黑 → 下白
    return ImageOps.colorize(g, top, bottom).convert("RGB")


def color_layer(mask: Image.Image, rgb: tuple[int, int, int]) -> Image.Image:
    lay = Image.new("RGBA", (N, N), (*rgb, 0))
    lay.putalpha(mask)
    return lay


def grad_layer(mask: Image.Image, top: tuple[int, int, int], bottom: tuple[int, int, int]) -> Image.Image:
    lay = full_vgrad(top, bottom).convert("RGBA")
    lay.putalpha(mask)
    return lay


def top_gloss_mask(body_mask: Image.Image, height_frac: float, strength: float) -> Image.Image:
    """主体上部由亮到暗的白色高光蒙版。"""
    gh = max(2, int(N * height_frac))
    ramp = ImageOps.invert(Image.linear_gradient("L").resize((N, gh), Image.BILINEAR))  # 上亮下暗
    gloss = Image.new("L", (N, N), 0)
    gloss.paste(ramp, (0, 0))
    gloss = gloss.point(lambda v: int(v * strength))
    return ImageChops.multiply(gloss, body_mask)


def thick_line(d: ImageDraw.ImageDraw, p1, p2, width: float, fill: int = 255, caps: bool = True):
    """带圆头的粗线。"""
    w = max(1, round(width))
    if caps:
        w = max(2, w)
    d.line([p1, p2], fill=fill, width=w)
    if caps:
        r = w / 2.0
        for (x, y) in (p1, p2):
            d.ellipse((x - r, y - r, x + r, y + r), fill=fill)


def fit_glyph(mask: Image.Image, scale: float = 1.0, center=(BASE_CX, BASE_CY)) -> Image.Image:
    """把以基准中心画的徽记蒙版，缩放并移动到指定中心。"""
    if scale == 1.0 and tuple(center) == (BASE_CX, BASE_CY):
        return mask
    cx, cy = center[0] * S, center[1] * S
    bcx, bcy = BASE_CX * S, BASE_CY * S
    a = 1.0 / scale
    c = bcx - cx * a
    f = bcy - cy * a
    return mask.transform((N, N), Image.AFFINE, (a, 0, c, 0, a, f), resample=Image.BICUBIC)


def add_drop_shadow(icon: Image.Image, dy: float = 3.2, blur: float = 4.5, opacity: float = 0.34) -> Image.Image:
    """给整枚图标加一层柔和投影，返回带投影的 RGBA 图。"""
    a = icon.getchannel("A")
    shifted = Image.new("L", (N, N), 0)
    shifted.paste(a, (0, round(dy * S)))
    blurred = shifted.filter(ImageFilter.GaussianBlur(blur * S)).point(lambda v: int(v * opacity))
    lay = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    lay.putalpha(blurred)
    return Image.alpha_composite(lay, icon)


def add_glyph_with_shadow(canvas: Image.Image, gm: Image.Image, rgb=(255, 255, 255)) -> Image.Image:
    sh = Image.new("L", (N, N), 0)
    sh.paste(gm, (0, round(1.6 * S)))
    sh = sh.filter(ImageFilter.GaussianBlur(round(1.8 * S))).point(lambda v: int(v * 0.30))
    canvas = Image.alpha_composite(canvas, color_layer(sh, (0, 0, 0)))
    canvas = Image.alpha_composite(canvas, color_layer(gm, rgb))
    return canvas


# --------------------------------------------------------------------------- #
# 四个徽记（L 蒙版，以 (BASE_CX, BASE_CY) 为基准中心，设计网格坐标）
# --------------------------------------------------------------------------- #
def glyph_feather() -> Image.Image:
    """Plume-UI：简约羽毛——带弧度的羽轴 + 右下略饱满的整片羽片 + 细镂空中轴 + 一处羽尖缺口 + 羽柄。"""
    m = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(m)

    # 羽轴：三次贝塞尔（左下 → 右上，中段略向右下弓起）
    p0 = (93.0 * S, 197.0 * S)
    dvec = (93.0 * S, -101.0 * S)
    nx, ny = 0.735, 0.678          # 右下方向单位法向
    bow = 8.0 * S                  # 中段弓起量
    b = bow / 0.75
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
        """返回羽轴上 t 处的点与外法向（屏幕坐标 y 向下，法向指向右下）。"""
        x, y = bez(t)
        dx, dy = dbez(t)
        ln = math.hypot(dx, dy)
        return (x, y), (-dy / ln, dx / ln)

    def half_width(t: float, side: int) -> float:
        t = max(0.0, min(1.0, t))
        wmax = 31.0 if side > 0 else 24.0      # 右下侧饱满，左上侧略收
        return wmax * S * math.sin(math.pi * (t ** 0.82))

    # 整片羽片轮廓
    ts = [i / 96.0 for i in range(97)]
    plus, minus = [], []
    for t in ts:
        (x, y), (nnx, nny) = frame(t)
        wp, wm = half_width(t, 1), half_width(t, -1)
        plus.append((x + nnx * wp, y + nny * wp))
        minus.append((x - nnx * wm, y - nny * wm))
    d.polygon(plus + minus[::-1], fill=255)

    # 细镂空中轴（顺着羽轴弯，露出底色）
    shaft_pts = [bez(0.10 + i * 0.012) for i in range(70)]
    d.line(shaft_pts, fill=0, width=round(4.0 * S), joint="curve")

    # 唯一一处羽尖缺口（右下侧）
    t = 0.76
    (cx_, cy_), (nnx, nny) = frame(t)
    w_at = half_width(t, 1)
    p_out = (cx_ + nnx * (w_at + 0.04 * 31.0 * S), cy_ + nny * (w_at + 0.04 * 31.0 * S))
    t2 = min(1.0, t + 0.055)
    (cx2, cy2), (n2x, n2y) = frame(t2)
    w2 = half_width(t2, 1)
    p_in = (cx2 + n2x * 0.20 * w2, cy2 + n2y * 0.20 * w2)
    thick_line(d, p_out, p_in, 4.0 * S, fill=0, caps=True)

    # 羽柄（白色，顺着羽轴方向伸出羽根）
    (x0, y0), (tg0x, tg0y) = frame(0.0)
    stem_start = (x0 - tg0x * 23.0 * S, y0 - tg0y * 23.0 * S)
    stem_pts = [stem_start] + [bez(t) for t in (0.03, 0.08, 0.14)]
    d.line(stem_pts, fill=255, width=round(7.0 * S), joint="curve")
    r = 3.5 * S
    d.ellipse((stem_start[0] - r, stem_start[1] - r, stem_start[0] + r, stem_start[1] + r), fill=255)
    return m


def glyph_cube() -> Image.Image:
    """Vastbox：等距体素方块（顶面最亮、左面次之、右面最暗，面间留细缝）。"""
    m = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(m)
    cx, cy = 128.0 * S, 156.0 * S
    s = 63.0 * S
    a = s * math.cos(math.radians(30))
    T = (cx, cy - s)
    UR = (cx + a, cy - s / 2)
    LR = (cx + a, cy + s / 2)
    B = (cx, cy + s)
    LL = (cx - a, cy + s / 2)
    UL = (cx - a, cy - s / 2)
    C = (cx, cy)
    d.polygon([T, UR, C, UL], fill=255)     # 顶面
    d.polygon([UL, C, B, LL], fill=205)     # 左面
    d.polygon([C, UR, LR, B], fill=130)     # 右面
    gap = 3.0 * S
    for p, q in ((C, UL), (C, UR), (C, B)):
        thick_line(d, p, q, gap, fill=0, caps=False)
    return m


def glyph_chip() -> Image.Image:
    """AIStation：带引脚的芯片，内部镂空「AI」字样。"""
    m = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(m)
    cx, cy = 128.0 * S, 156.0 * S
    half = 44.0 * S
    rad = 19.0 * S
    pin_len = 15.0 * S
    pin_w = 8.5 * S
    for o in (-25 * S, 0, 25 * S):
        thick_line(d, (cx + o, cy - half + 2), (cx + o, cy - half - pin_len), pin_w, 255)
        thick_line(d, (cx + o, cy + half - 2), (cx + o, cy + half + pin_len), pin_w, 255)
        thick_line(d, (cx - half + 2, cy + o), (cx - half - pin_len, cy + o), pin_w, 255)
        thick_line(d, (cx + half - 2, cy + o), (cx + half + pin_len, cy + o), pin_w, 255)
    d.rounded_rectangle((cx - half, cy - half, cx + half, cy + half), radius=rad, fill=255)
    font = ImageFont.truetype(FONT_LATIN_BOLD, round(56 * S))
    tb = d.textbbox((0, 0), "AI", font=font)
    tw, th = tb[2] - tb[0], tb[3] - tb[1]
    d.text((cx - tw / 2 - tb[0], cy - th / 2 - tb[1] - 1.2 * S), "AI", font=font, fill=0)
    return m


def glyph_m() -> Image.Image:
    """minixlu：粗几何字母 M。"""
    m = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(m)
    pts = [
        (78, 204), (78, 104), (101.5, 104), (128, 146), (154.5, 104), (178, 104),
        (178, 204), (155, 204), (155, 150), (128, 192), (101, 150), (101, 204),
    ]
    d.polygon([(x * S, y * S) for x, y in pts], fill=255)
    return m


def glyph_bird() -> Image.Image:
    """Plume-UI：直接使用引擎图标库里的 鸟.png（白色实心、透明底）作为徽记，居中放在基准中心。"""
    src = Image.open(BIRD_PNG).convert("RGBA")
    alpha = src.getchannel("A").crop(src.getchannel("A").getbbox())
    tw = round(BIRD_WIDTH * S)
    th = round(tw * alpha.height / alpha.width)
    alpha = alpha.resize((tw, th), Image.LANCZOS)
    m = Image.new("L", (N, N), 0)
    x = round(BASE_CX * S - tw / 2)
    y = round(BASE_CY * S - th / 2)
    m.paste(alpha, (x, y))
    return m


GLYPHS = {"feather": glyph_feather, "cube": glyph_cube, "chip": glyph_chip, "m": glyph_m, "bird": glyph_bird}


# --------------------------------------------------------------------------- #
# 两种风格整图绘制（1024×1024 RGBA）
# --------------------------------------------------------------------------- #
def draw_style_a(meta: dict) -> Image.Image:
    """方案 A：彩色文件夹 + 白色徽记。"""
    canvas = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    back = hex_rgb(meta["back"])
    back_top = mix(back, (255, 255, 255), 0.20)

    # 1) 背板 + 左上标签
    tab_mask = rrect_mask((18, 28, 122, 92), 18)
    back_mask = rrect_mask((18, 50, 238, 232), 24)
    sil_back = ImageChops.lighter(tab_mask, back_mask)
    canvas = Image.alpha_composite(canvas, grad_layer(sil_back, back_top, back))

    # 2) 前面板
    front_mask = rrect_mask((14, 80, 242, 234), 26)
    canvas = Image.alpha_composite(
        canvas, grad_layer(front_mask, hex_rgb(meta["top"]), hex_rgb(meta["bottom"]))
    )
    # 2b) 顶部高光
    gloss = top_gloss_mask(front_mask, 0.20, 0.30)
    canvas = Image.alpha_composite(canvas, color_layer(gloss, (255, 255, 255)))

    # 3) 白色徽记（带轻微投影）
    gm = fit_glyph(GLYPHS[meta["glyph"]](), 1.0, (128, 156))
    canvas = add_glyph_with_shadow(canvas, gm)

    # 4) 整体柔和投影
    return add_drop_shadow(canvas)


def draw_style_b(meta: dict) -> Image.Image:
    """方案 B：圆角方块 App 图标 + 白色徽记。"""
    canvas = Image.new("RGBA", (N, N), (0, 0, 0, 0))

    body_mask = rrect_mask((22, 22, 234, 234), 50)
    canvas = Image.alpha_composite(
        canvas, grad_layer(body_mask, hex_rgb(meta["top"]), hex_rgb(meta["bottom"]))
    )
    # 上半白色高光
    gloss = top_gloss_mask(body_mask, 0.42, 0.26)
    canvas = Image.alpha_composite(canvas, color_layer(gloss, (255, 255, 255)))
    # 内描边
    ring = Image.new("L", (N, N), 0)
    ImageDraw.Draw(ring).rounded_rectangle(
        tuple(round(v * S) for v in (26.5, 26.5, 229.5, 229.5)),
        radius=round(45.5 * S), outline=255, width=round(2.2 * S),
    )
    canvas = Image.alpha_composite(canvas, color_layer(ring.point(lambda v: int(v * 0.30)), (255, 255, 255)))

    # 白色徽记（居中放大）
    gm = fit_glyph(GLYPHS[meta["glyph"]](), 1.22, (128, 127))
    canvas = add_glyph_with_shadow(canvas, gm)

    return add_drop_shadow(canvas)


STYLES = {"a": ("方案A", draw_style_a), "b": ("方案B", draw_style_b)}


# --------------------------------------------------------------------------- #
# 输出：多尺寸 PNG + 打包 ICO
# --------------------------------------------------------------------------- #
def render_sizes(master: Image.Image) -> dict[int, Image.Image]:
    out = {}
    for sz in ICO_SIZES:
        img = master if sz == N else master.resize((sz, sz), Image.LANCZOS)
        out[sz] = img
    return out


def write_ico(path: Path, sizes: dict[int, Image.Image]):
    """把多张 PNG 尺寸图打包成一个 .ico（PNG 压缩条目，Vista+ 原生支持）。"""
    order = sorted(sizes, reverse=True)
    blobs = []
    for sz in order:
        buf = io.BytesIO()
        sizes[sz].save(buf, format="PNG", optimize=True)
        blobs.append(buf.getvalue())
    out = bytearray(struct.pack("<HHH", 0, 1, len(order)))
    offset = 6 + 16 * len(order)
    for sz, data in zip(order, blobs):
        dim = 0 if sz >= 256 else sz
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for data in blobs:
        out += data
    path.write_bytes(bytes(out))


def generate(style_keys: list[str]):
    for sk in style_keys:
        style_name, draw_fn = STYLES[sk]
        out_style = OUT_DIR / sk
        out_style.mkdir(parents=True, exist_ok=True)
        for key in ORDER:
            meta = PROJECTS[key]
            master = draw_fn(meta)
            sizes = render_sizes(master)
            write_ico(out_style / f"{meta['ico']}.ico", sizes)
            sizes[256].save(out_style / f"{meta['ico']}_256.png")
        print(f"[ok] {style_name} -> {out_style}")
    render_previews(style_keys)


# --------------------------------------------------------------------------- #
# 预览图
# --------------------------------------------------------------------------- #
def _font(path: str, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(path, size)


def _load_sizes(style_key: str, key: str) -> dict[int, Image.Image]:
    out = {}
    for sz in (256, 128, 64, 48, 32, 24, 16):
        im = Image.open(OUT_DIR / style_key / f"{PROJECTS[key]['ico']}_{256 if sz == 256 else sz}.png")
        out[sz] = im
    return out


def _sizes_for(style_key: str, key: str) -> dict[int, Image.Image]:
    """从 .ico 里重建各尺寸 PNG 供预览（统一走同一套源，不额外落盘小图）。"""
    # 直接从生成逻辑重画太浪费，这里按需从 256 主图缩（与 ico 内实际条目一致已由 LANCZOS 保证）
    master = Image.open(OUT_DIR / style_key / f"{PROJECTS[key]['ico']}_256.png").convert("RGBA")
    res = {}
    for sz in (256, 128, 64, 48, 32, 24, 16):
        res[sz] = master if sz == 256 else master.resize((sz, sz), Image.LANCZOS)
    return res


def render_previews(style_keys: list[str]):
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    for sk in style_keys:
        _preview_single(sk)
    if "a" in style_keys and "b" in style_keys:
        _preview_compare()


def _preview_single(sk: str):
    style_name, _ = STYLES[sk]
    W, H = 1280, 850
    BG = (27, 28, 31)
    FG = (242, 242, 245)
    SUB = (154, 155, 164)
    LINE = (58, 59, 66)
    sheet = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(sheet)

    f_title = _font(FONT_CN_BOLD, 28)
    f_sub = _font(FONT_CN, 15)
    f_name = _font(FONT_LATIN_BOLD, 21)
    f_desc = _font(FONT_CN, 15)
    f_sec = _font(FONT_CN_BOLD, 15)
    f_tiny = _font(FONT_CN, 12)
    f_row = _font(FONT_CN, 18)

    if sk == "a":
        title = "方案 A · 彩色文件夹造型"
    else:
        title = "方案 B · 圆角方块 App 图标造型"
    d.text((48, 24), title, font=f_title, fill=FG)
    d.text((48, 68), "上排为 256px 原图（展示 176px）· 中排为 64 / 48 / 32 / 16 实际像素 · 下排为资源管理器 44px 列表模拟（深色 / 浅色）",
           font=f_sub, fill=SUB)

    col_w = (W - 96) / 4.0
    centers = [round(48 + col_w * (i + 0.5)) for i in range(4)]

    # ---- 大图 + 名字 ----
    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes_for(sk, key)
        big = sizes[256].resize((176, 176), Image.LANCZOS)
        cx = centers[i]
        sheet.paste(big, (cx - 88, 102), big)
        d.text((cx, 300), meta["label"], font=f_name, fill=FG, anchor="mm")
        d.text((cx, 326), meta["title"], font=f_desc, fill=SUB, anchor="mm")

    d.line([(48, 352), (W - 48, 352)], fill=LINE, width=1)

    # ---- 实际尺寸 ----
    d.text((48, 366), "实际像素尺寸（从左到右：64 · 48 · 32 · 16 px）", font=f_sec, fill=SUB)
    row_bottom = 490
    for i, key in enumerate(ORDER):
        sizes = _sizes_for(sk, key)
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

    # ---- 深色面板 ----
    panel_dark = (32, 33, 36)
    border = (60, 61, 68)
    d.rounded_rectangle((48, 564, 632, 822), radius=10, fill=panel_dark, outline=border, width=1)
    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes_for(sk, key)
        im = sizes[48].resize((44, 44), Image.LANCZOS)
        y = 576 + i * 60
        sheet.paste(im, (72, y), im)
        d.text((132, y + 22), meta["label"], font=f_row, fill=(236, 236, 240), anchor="lm")

    # ---- 浅色面板 ----
    d.rounded_rectangle((648, 564, 1232, 822), radius=10, fill=(243, 243, 246), outline=(214, 214, 220), width=1)
    for i, key in enumerate(ORDER):
        meta = PROJECTS[key]
        sizes = _sizes_for(sk, key)
        im = sizes[48].resize((44, 44), Image.LANCZOS)
        y = 576 + i * 60
        sheet.paste(im, (672, y), im)
        d.text((732, y + 22), meta["label"], font=f_row, fill=(30, 30, 34), anchor="lm")

    path = PREVIEW_DIR / f"预览-{style_name}.png"
    sheet.save(path)
    print(f"[preview] {path}")


def _preview_compare():
    W, H = 1280, 560
    BG = (24, 25, 28)
    FG = (242, 242, 245)
    SUB = (154, 155, 164)
    sheet = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(sheet)
    f_title = _font(FONT_CN_BOLD, 26)
    f_rowlab = _font(FONT_CN_BOLD, 19)
    f_latin = _font(FONT_LATIN_BOLD, 18)
    f_sub = _font(FONT_CN, 14)

    d.text((48, 24), "两种风格对比（同一套配色与徽记）", font=f_title, fill=FG)

    row_top = [92, 328]
    for r, sk in enumerate(("a", "b")):
        style_name, _ = STYLES[sk]
        y0 = row_top[r]
        d.text((48, y0 + 46), f"方案 {'A' if sk == 'a' else 'B'}", font=f_rowlab, fill=FG)
        d.text((48, y0 + 78), "彩色文件夹造型" if sk == "a" else "圆角方块造型", font=f_sub, fill=SUB)
        for i, key in enumerate(ORDER):
            meta = PROJECTS[key]
            sizes = _sizes_for(sk, key)
            im = sizes[256].resize((128, 128), Image.LANCZOS)
            cx = 300 + i * 250
            sheet.paste(im, (cx, y0), im)
            d.text((cx + 64, y0 + 142), meta["label"], font=f_latin, fill=SUB, anchor="mm")

    path = PREVIEW_DIR / "方案对比.png"
    sheet.save(path)
    print(f"[preview] {path}")


# --------------------------------------------------------------------------- #
# 应用：把选中的方案写到 F 盘 4 个项目根目录
# --------------------------------------------------------------------------- #
FILE_ATTRIBUTE_READONLY = 0x1
FILE_ATTRIBUTE_HIDDEN = 0x2
FILE_ATTRIBUTE_SYSTEM = 0x4


def _set_attrs(path: Path, add: int):
    k32 = ctypes.windll.kernel32
    attrs = k32.GetFileAttributesW(str(path))
    if attrs == 0xFFFFFFFF:
        raise OSError(f"GetFileAttributesW failed: {path}")
    if not k32.SetFileAttributesW(str(path), attrs | add):
        raise OSError(f"SetFileAttributesW failed: {path}")


def _refresh_shell(roots: list[Path]):
    shell32 = ctypes.windll.shell32
    SHCNE_UPDATEDIR = 0x00001000
    SHCNF_PATHW = 0x0005
    for r in roots:
        shell32.SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, ctypes.c_wchar_p(str(r)), None)
    SHCNE_ASSOCCHANGED = 0x08000000
    SHCNF_IDLIST = 0x0000
    shell32.SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, None, None)
    try:
        subprocess.run(["ie4uinit.exe", "-show"], check=False, timeout=20)
    except OSError:
        pass


def _clear_attrs_for_write(path: Path):
    """覆盖前清掉隐藏/系统/只读属性（否则 Python 以写模式打开已有隐藏文件会被拒绝）。"""
    if path.exists():
        ctypes.windll.kernel32.SetFileAttributesW(str(path), 0x80)  # FILE_ATTRIBUTE_NORMAL


def apply_style(sk: str):
    src_dir = OUT_DIR / sk
    if not (src_dir / f"{PROJECTS[ORDER[0]]['ico']}.ico").exists():
        raise SystemExit(f"找不到 {src_dir} 下的 ico，请先运行：python make_icons.py --style {sk}")

    done_roots = []
    for key in ORDER:
        meta = PROJECTS[key]
        root = Path(meta["root"])
        if not root.is_dir():
            print(f"[skip] 项目根目录不存在：{root}")
            continue
        dst_ico = root / "folder-icon.ico"
        dst_ini = root / "desktop.ini"
        _clear_attrs_for_write(dst_ico)
        _clear_attrs_for_write(dst_ini)
        dst_ico.write_bytes((src_dir / f"{meta['ico']}.ico").read_bytes())
        dst_ini.write_bytes(b"[.ShellClassInfo]\r\nIconResource=folder-icon.ico,0\r\n")
        _set_attrs(dst_ico, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)
        _set_attrs(dst_ini, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)
        _set_attrs(root, FILE_ATTRIBUTE_READONLY)   # 文件夹“只读”= 已自定义（不代表不可写）
        done_roots.append(root)
        print(f"[apply] {root}  <-  {style_name_of(sk)}  ({meta['label']})")

    _refresh_shell(done_roots)
    print("[done] 已刷新图标缓存。若资源管理器未立即变化，按 F5 刷新或重开窗口。")


def style_name_of(sk: str) -> str:
    return STYLES[sk][0]


# --------------------------------------------------------------------------- #
def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass
    ap = argparse.ArgumentParser(description="生成 / 应用 4 个项目文件夹图标")
    ap.add_argument("--style", choices=["a", "b"], help="只生成指定方案")
    ap.add_argument("--apply", choices=["a", "b"], help="把指定方案应用到 F 盘 4 个项目")
    args = ap.parse_args()

    if args.apply:
        apply_style(args.apply)
        return
    keys = [args.style] if args.style else ["a", "b"]
    generate(keys)


if __name__ == "__main__":
    main()