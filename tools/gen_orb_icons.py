# -*- coding: utf-8 -*-
"""生成环形菜单悬浮球（OrbMenu）6 个白色实心图标（256×256，透明底，矢量 SDF 绘制）。

替代原来 6 张手绘/低精度 PNG。口径与 tools/gen_ui_motion_icons.py 一致：
纯标准库（不依赖 Pillow），形状用「有向距离场（圆/胶囊/圆角盒/多边形）」布尔组合，
4×4 超采样出抗锯齿阿尔法，纯白 (255,255,255) + 透明背景 —— 白色才能被
ImageSystem.draw 的 tint 乘算染成主题对比色。

产物（写进 assets/images/orb 与 0-Release/assets/images/orb，名称与 ORB_MENU_ITEMS 一致）：
    setting.png     齿轮（设置）
    shop.png        购物车（商店）
    video.png       摄像机（录制）
    screenshot.png  相机（截图）
    feedback.png    聊天气泡（反馈）
    help.png        问号（帮助）
另出预览图（深灰底 + 白图标）到系统临时目录，方便肉眼验收。

用法：
    python tools/gen_orb_icons.py                  # 写仓库 assets + 0-Release/assets
    python tools/gen_orb_icons.py --out <目录>      # 只写指定目录
    python tools/gen_orb_icons.py --preview-only    # 只出预览图
"""

import argparse
import math
import os
import struct
import tempfile
import zlib

S = 256            # 画布边长（用户要求 256×256）
SS = 4             # 每像素 4×4 超采样
INF = 1e30


# ---------- PNG 写出（RGBA8） ----------
def write_png(path, w, h, rgba):
    raw = bytearray()
    for y in range(h):
        raw.append(0)                       # filter 0
        raw += rgba[y * w * 4:(y + 1) * w * 4]

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 9)) +
           chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


# ---------- 有向距离原语（<= 0 在内部） ----------
def d_circle(px, py, cx, cy, r):
    return math.hypot(px - cx, py - cy) - r


def d_capsule(px, py, ax, ay, bx, by, r):
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    L = vx * vx + vy * vy
    t = 0.0 if L <= 1e-9 else max(0.0, min(1.0, (wx * vx + wy * vy) / L))
    return math.hypot(wx - vx * t, wy - vy * t) - r


def d_box(px, py, cx, cy, hw, hh, r):
    """圆角矩形：中心 (cx,cy)，半宽高 (hw,hh)，圆角 r（0 = 直角）。"""
    qx = abs(px - cx) - hw + r
    qy = abs(py - cy) - hh + r
    return min(max(qx, qy), 0.0) + math.hypot(max(qx, 0.0), max(qy, 0.0)) - r


def d_rot_box(px, py, cx, cy, hw, hh, ang, r):
    """绕自身中心旋转 ang（弧度）的圆角矩形（局部 x 轴 = 径向）。"""
    dx, dy = px - cx, py - cy
    ca, sa = math.cos(ang), math.sin(ang)
    lx = dx * ca + dy * sa
    ly = -dx * sa + dy * ca
    return d_box(lx, ly, 0.0, 0.0, hw, hh, r)


def d_poly(px, py, pts):
    """简单多边形有向距离（负=内部；iq 的最近边 + 穿越计数定号）。"""
    n = len(pts)
    d2 = INF
    s = 1.0
    for i in range(n):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % n]
        ex, ey = bx - ax, by - ay
        wx, wy = px - ax, py - ay
        L = ex * ex + ey * ey
        t = 0.0 if L <= 1e-9 else max(0.0, min(1.0, (wx * ex + wy * ey) / L))
        qx, qy = wx - ex * t, wy - ey * t
        dd = qx * qx + qy * qy
        if dd < d2:
            d2 = dd
        # 穿越计数定号（iq sdPolygon 原式；除以 ey 时该边一定跨过 py，ey != 0）
        if ((ay > py) != (by > py)) and (px < ex * (py - ay) / ey + ax):
            s = -s
    return s * math.sqrt(d2)


# ---------- 光栅化（4×4 超采样 → 白 + 阿尔法） ----------
def raster(fn):
    out = bytearray(S * S * 4)
    inv = 1.0 / SS
    n = SS * SS
    for y in range(S):
        row = y * S * 4
        for x in range(S):
            cov = 0
            for sy in range(SS):
                py = y + (sy + 0.5) * inv
                for sx in range(SS):
                    px = x + (sx + 0.5) * inv
                    if fn(px, py) <= 0.0:
                        cov += 1
            a = (cov * 255 + n // 2) // n
            i = row + x * 4
            out[i] = 255
            out[i + 1] = 255
            out[i + 2] = 255
            out[i + 3] = a
    return bytes(out)


# ============================================================
# 6 枚图标（256 画布，居中，四周留 16px 以上安全边）
# ============================================================
def icon_setting():
    """齿轮：8 齿（旋转圆角盒并到圆盘上，中心开孔）。"""
    cx = cy = 128.0
    teeth = 8
    tc = 88.0          # 齿中心距
    hw, hh, tr = 22.0, 19.5, 9.0
    angs = [k * 2.0 * math.pi / teeth for k in range(teeth)]
    cs = [(cx + tc * math.cos(a), cy + tc * math.sin(a)) for a in angs]

    def f(px, py):
        d = d_circle(px, py, cx, cy, 84.0)
        for (tx, ty), a in zip(cs, angs):
            t = d_rot_box(px, py, tx, ty, hw, hh, a, tr)
            if t < d:
                d = t
        return max(d, -d_circle(px, py, cx, cy, 34.0))   # 中心孔
    return f


def icon_shop():
    """购物车：车斗梯形 + 左上把手钩 + 两只轮子。"""
    basket = [(90.0, 72.0), (236.0, 72.0), (210.0, 162.0), (108.0, 162.0)]

    def f(px, py):
        d = d_poly(px, py, basket)
        d = min(d, d_capsule(px, py, 32.0, 42.0, 62.0, 42.0, 11.0))    # 把手横段
        d = min(d, d_capsule(px, py, 62.0, 42.0, 92.0, 84.0, 11.0))    # 把手斜段（接车斗）
        d = min(d, d_circle(px, py, 122.0, 204.0, 19.0))               # 左轮
        d = min(d, d_circle(px, py, 192.0, 204.0, 19.0))               # 右轮
        return d
    return f


def icon_video():
    """摄像机：圆角机身 + 右侧镜头块 + 连接短桥。"""
    def f(px, py):
        d = d_box(px, py, 100.0, 128.0, 66.0, 48.0, 20.0)       # 机身 34..166 / 80..176
        d = min(d, d_box(px, py, 206.0, 128.0, 28.0, 32.0, 12.0))  # 镜头 178..234 / 96..160
        d = min(d, d_capsule(px, py, 160.0, 128.0, 186.0, 128.0, 12.0))  # 连接桥
        return d
    return f


def icon_screenshot():
    """相机：圆角机身 + 顶部取景凸台 + 镜头环（外圆挖内圆）+ 右上闪光孔。"""
    def f(px, py):
        d = d_box(px, py, 128.0, 142.0, 92.0, 60.0, 22.0)       # 机身 36..220 / 82..202
        d = min(d, d_box(px, py, 128.0, 76.0, 36.0, 22.0, 10.0))   # 凸台 92..164 / 54..98
        d = min(d, d_circle(px, py, 128.0, 142.0, 48.0))           # 镜头外圈
        d = max(d, -d_circle(px, py, 128.0, 142.0, 30.0))          # 镜头内孔（环）
        d = max(d, -d_circle(px, py, 192.0, 104.0, 9.0))           # 闪光孔
        return d
    return f


def icon_feedback():
    """反馈：圆角聊天气泡 + 左下尾巴 + 三个点孔。"""
    tail = [(54.0, 162.0), (84.0, 230.0), (122.0, 180.0)]
    dots = [(88.0, 110.0), (128.0, 110.0), (168.0, 110.0)]

    def f(px, py):
        d = d_box(px, py, 128.0, 110.0, 100.0, 72.0, 38.0)     # 气泡 28..228 / 38..182
        d = min(d, d_poly(px, py, tail))
        for (dx, dy) in dots:
            d = max(d, -d_circle(px, py, dx, dy, 13.0))         # 三个点孔
        return d
    return f


def icon_help():
    """帮助：问号（圆弧钩 + 短竖 + 圆点）。"""
    cx, cy, R, hr = 128.0, 88.0, 44.0, 14.0
    a0, sweep = 190.0, 250.0
    steps = 20
    segs = []
    prev = None
    for i in range(steps + 1):
        a = math.radians(a0 + sweep * i / steps)
        p = (cx + R * math.cos(a), cy + R * math.sin(a))
        if prev is not None:
            segs.append((prev[0], prev[1], p[0], p[1]))
        prev = p
    ex, ey = prev
    stem_end = (128.0, 152.0)

    def f(px, py):
        d = INF
        for (ax, ay, bx, by) in segs:
            t = d_capsule(px, py, ax, ay, bx, by, hr)
            if t < d:
                d = t
        d = min(d, d_capsule(px, py, ex, ey, stem_end[0], stem_end[1], hr))
        d = min(d, d_circle(px, py, 128.0, 198.0, 18.0))       # 点
        return d
    return f


ICONS = [
    ("setting.png", icon_setting),
    ("shop.png", icon_shop),
    ("video.png", icon_video),
    ("screenshot.png", icon_screenshot),
    ("feedback.png", icon_feedback),
    ("help.png", icon_help),
]


# ---------- 预览（深灰底 + 白图标，3× 放大拼一排） ----------
def preview(icons, path, scale=1):
    pad = 16
    cell = S * scale
    cols = len(icons)
    w = pad + (cell + pad) * cols
    h = pad * 2 + cell
    out = bytearray(w * h * 4)
    for i in range(0, len(out), 4):
        out[i], out[i + 1], out[i + 2], out[i + 3] = 36, 38, 44, 255
    for idx, rgba in enumerate(icons):
        ox = pad + idx * (cell + pad)
        oy = pad
        for y in range(cell):
            for x in range(cell):
                a = rgba[((y // scale) * S + (x // scale)) * 4 + 3] / 255.0
                i = ((oy + y) * w + (ox + x)) * 4
                for c in range(3):
                    out[i + c] = int(out[i + c] * (1.0 - a) + 255 * a)
    write_png(path, w, h, bytes(out))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=None, help="只写这个目录")
    ap.add_argument("--preview-only", action="store_true", help="只出预览图不写图标")
    args = ap.parse_args()

    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)

    rendered = []
    for name, fn in ICONS:
        rendered.append((name, raster(fn())))
        print("raster:", name, flush=True)

    pv = os.path.join(tempfile.gettempdir(), "orb_icons_preview.png")
    preview([data for _, data in rendered], pv)
    print("preview:", pv)

    if args.preview_only:
        return

    dirs = [args.out] if args.out else [
        os.path.join(root, "assets", "images", "orb"),
        os.path.join(root, "0-Release", "assets", "images", "orb"),
    ]
    for d in dirs:
        os.makedirs(d, exist_ok=True)
        for name, data in rendered:
            write_png(os.path.join(d, name), S, S, data)
        print("written:", d)


if __name__ == "__main__":
    main()