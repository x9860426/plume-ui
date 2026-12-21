# -*- coding: utf-8 -*-
"""生成触摸运动按钮的白色实心图标（128×128，透明底）。

纯标准库：不依赖 Pillow。形状用「胶囊 / 圆」拼，4×4 超采样出抗锯齿阿尔法，
白实心 + 透明背景，和 assets/images/1图标/白实心图标 里其它图标同口径。

产物（写进传进来的目录）：
    潜行.png   半蹲的人（潜行态）
    上升.png   上箭头（飞行升）
    下降.png   下箭头（飞行降）
另出一张 预览_运动按钮图标.png（深灰底，白色图标，方便肉眼验收）。

用法：
    python tools/gen_ui_motion_icons.py                      # 同时写仓库 assets 和 0-Release/assets
    python tools/gen_ui_motion_icons.py --out <目录>          # 只写指定目录
"""

import argparse
import os
import struct
import zlib
import math

S = 128            # 画布边长
SS = 4             # 每像素 4×4 超采样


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


# ---------- 形状：点到形状的有向距离（返回 <= 0 在内部，= 到边界的距离） ----------
def dist_circle(px, py, cx, cy, r):
    return math.hypot(px - cx, py - cy) - r


def dist_capsule(px, py, ax, ay, bx, by, r):
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    L = vx * vx + vy * vy
    t = 0.0 if L <= 1e-9 else max(0.0, min(1.0, (wx * vx + wy * vy) / L))
    return math.hypot(wx - vx * t, wy - vy * t) - r


def raster(shapes, w=S, h=S):
    """shapes: [(fn, ) ...]，每个 fn(x,y) 返回有向距离。返回 RGBA bytes（纯白 + 阿尔法）。"""
    out = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            cov = 0
            for sy in range(SS):
                for sx in range(SS):
                    px = x + (sx + 0.5) / SS
                    py = y + (sy + 0.5) / SS
                    d = min(f(px, py) for f in shapes)
                    if d <= 0.0:
                        cov += 1
            a = int(round(cov * 255.0 / (SS * SS)))
            i = (y * w + x) * 4
            out[i + 0] = 255
            out[i + 1] = 255
            out[i + 2] = 255
            out[i + 3] = a
    return bytes(out)


# ---------- 三枚图标 ----------
def icon_sneak():
    """半蹲的人（侧视、朝左）：头在前上方，脊背一条斜线往后压，两腿都屈着。
    四肢故意画细、彼此留缝 —— 30px 上下还能读出「蹲着」，而不是一团白。"""
    shapes = [
        lambda x, y: dist_circle(x, y, 35, 27, 11.5),                # 头
        lambda x, y: dist_capsule(x, y, 43, 38, 70, 51, 9),          # 脊背（前倾）
        lambda x, y: dist_capsule(x, y, 50, 44, 57, 63, 5.5),         # 垂下的手臂
        lambda x, y: dist_capsule(x, y, 72, 53, 86, 73, 7),          # 前大腿
        lambda x, y: dist_capsule(x, y, 86, 73, 64, 85, 6.5),        # 前小腿（脚朝左）
        lambda x, y: dist_capsule(x, y, 64, 55, 54, 75, 7),          # 后大腿
        lambda x, y: dist_capsule(x, y, 54, 75, 33, 85, 6.5),        # 后小腿
    ]
    return raster(shapes)


def _arrow(up):
    """粗箭：一个 V 形箭头 + 一根杆，杆的尾端圆头。"""
    if up:
        shapes = [
            lambda x, y: dist_capsule(x, y, 40, 66, 64, 38, 8),      # 左翼
            lambda x, y: dist_capsule(x, y, 64, 38, 88, 66, 8),      # 右翼
            lambda x, y: dist_capsule(x, y, 64, 58, 64, 104, 10),    # 杆
        ]
    else:
        shapes = [
            lambda x, y: dist_capsule(x, y, 40, 62, 64, 90, 8),
            lambda x, y: dist_capsule(x, y, 64, 90, 88, 62, 8),
            lambda x, y: dist_capsule(x, y, 64, 24, 64, 70, 10),
        ]
    return raster(shapes)


def preview(icons, path, scale=2):
    """深灰底 + 白色图标拼一张，方便肉眼验收（白图标在白底上看不见）。"""
    pad = 16 * scale
    cell = S * scale
    w = pad + (cell + pad) * len(icons)
    h = pad * 2 + cell
    out = bytearray(w * h * 4)
    for i in range(0, len(out), 4):
        out[i + 0] = 32
        out[i + 1] = 34
        out[i + 2] = 38
        out[i + 3] = 255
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
    args = ap.parse_args()

    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    dirs = [args.out] if args.out else [
        os.path.join(root, "assets", "images", "1图标", "白实心图标"),
        os.path.join(root, "0-Release", "assets", "images", "1图标", "白实心图标"),
    ]

    sneak = icon_sneak()
    up = _arrow(True)
    down = _arrow(False)
    items = [("潜行.png", sneak), ("上升.png", up), ("下降.png", down)]

    for d in dirs:
        os.makedirs(d, exist_ok=True)
        for name, data in items:
            write_png(os.path.join(d, name), S, S, data)
        preview([sneak, up, down], os.path.join(d, "预览_运动按钮图标.png"))
        print("written:", d)


if __name__ == "__main__":
    main()
