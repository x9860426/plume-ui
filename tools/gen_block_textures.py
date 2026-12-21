#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Vastbox 内置方块贴图生成器（分辨率可调，默认 16×16）
================================================================================
用法：
    python tools/gen_block_textures.py                 # 16×16，输出到 mods\16x_内置方块贴图
    python tools/gen_block_textures.py --size 16       # 同上
    python tools/gen_block_textures.py --size 24 out   # 指定尺寸与输出目录

产物：
    mod.lua
    textures/blocks/<方块id>/faces.txt + f0.png / f1.png / f2.png
    预览.png                     （放大拼图，肉眼验收用；不是截图）

口径：
    · 只给「有名字」的内置方块生成，没名字的（block15/19/20/21/25/26/27/28）跳过；
    · 贴图由脚本按方块语义程序化生成，不依赖任何外部素材、不靠外部贴图缩放；
    · 全部确定性随机（每个方块固定种子），重复跑结果完全一致；
    · 一个尺寸一套脚本：几何按比例、数量按面积/边长派生，禁止再写第二份分尺寸脚本。

尺度拆成三种，别混用（这是 16×16 不难看的关键）：
    px(v)  长度/半径 —— 按 S/32 缩（32 时就是原值）
    ct(n)  噪点/填充类数量 —— 按面积缩（S²/32²）
    ft(n)  特征物数量（星点/裂纹/斑块）—— 按边长缩（S/32），少了就没特征，别按面积砍
"""
import math
import os
import random
import struct
import sys
import zlib

S = 16  # 当前出图分辨率；main() 按 --size 改，绘图函数都读它


# ============================================================
# 尺度派生（唯一入口，禁止在各画法里裸写像素）
# ============================================================
def px(v):
    """长度类：32×32 时等于原值，16×16 时减半（最小 1px）。"""
    return max(1, int(round(v * S / 32.0)))


def ct(n):
    """噪点类数量：按面积缩，铺满度不变。"""
    return max(1, int(round(n * (S * S) / 1024.0)))


def ft(n):
    """特征物数量：按边长缩，保住「看得见的那几颗」。"""
    return max(1, int(round(n * S / 32.0)))


# ============================================================
# PNG 编码（RGBA8，filter 0，纯标准库）
# ============================================================
def _chunk(tag, data):
    body = tag + data
    return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body) & 0xFFFFFFFF)


def write_png(path, rows):
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for p in row:
            raw += bytes((int(p[0]), int(p[1]), int(p[2]), int(p[3])))
    ihdr = struct.pack('>IIBBBBB', len(rows[0]), len(rows), 8, 6, 0, 0, 0)
    blob = (b'\x89PNG\r\n\x1a\n' + _chunk(b'IHDR', ihdr) +
            _chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + _chunk(b'IEND', b''))
    d = os.path.dirname(path)
    if d:
        os.makedirs(d, exist_ok=True)
    with open(path, 'wb') as f:
        f.write(blob)


# ============================================================
# 画布基础
# ============================================================
def clampi(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def canvas(color, alpha=255):
    return [[[color[0], color[1], color[2], alpha] for _ in range(S)] for _ in range(S)]


def put(cv, x, y, c, a=255):
    if 0 <= x < S and 0 <= y < S:
        cv[y][x] = [clampi(c[0]), clampi(c[1]), clampi(c[2]), a]


def get(cv, x, y):
    return cv[y % S][x % S]


def shade(c, k):
    return (clampi(c[0] * k), clampi(c[1] * k), clampi(c[2] * k))


def wdist(x0, y0, x1, y1):
    """无缝环绕距离（贴图四边要对得上，不能有接缝）。"""
    dx = abs(x0 - x1)
    dy = abs(y0 - y1)
    return min(dx, S - dx), min(dy, S - dy)


def noise_fill(cv, rnd, base, amp, alpha=255):
    for y in range(S):
        for x in range(S):
            put(cv, x, y, (base[0] + rnd.randint(-amp, amp),
                           base[1] + rnd.randint(-amp, amp),
                           base[2] + rnd.randint(-amp, amp)), alpha)


def tone_fill(cv, rnd, base, amp, alpha=255):
    """中性材料（石砖/灰烬/碎石）只抖明暗：三通道加同一个偏移。
    各通道各抖会在灰面上抖出紫斑/粉斑，16px 上一眼就能看见。"""
    for y in range(S):
        for x in range(S):
            t = rnd.randint(-amp, amp)
            put(cv, x, y, (base[0] + t, base[1] + t, base[2] + t), alpha)


# ============================================================
# 通用花纹
# ============================================================
def voronoi_stones(cv, rnd, dark, light, rough=12, edge_px=1.0):
    """无缝 Voronoi 石块：每格一块石头，边界压暗，格内带亮度扰动。
    格数按边长派生（S/4：32→8 格，16→4 格），16px 上再细分就只剩噪点。"""
    cells = max(3, int(round(S / 4.0)))
    pts = [(rnd.uniform(0, S), rnd.uniform(0, S), rnd.uniform(0.82, 1.18),
            rnd.randint(-rough, rough)) for _ in range(cells)]
    for y in range(S):
        for x in range(S):
            d0 = d1 = 1e9
            best = 0
            for i, (pxx, pyy, sc, _t) in enumerate(pts):
                dx, dy = wdist(x + 0.5, y + 0.5, pxx, pyy)
                d = math.hypot(dx, dy * 0.98) * sc
                if d < d0:
                    d1, d0, best = d0, d, i
                elif d < d1:
                    d1 = d
            tone = pts[best][3]
            base = (clampi(light[0] + tone), clampi(light[1] + tone), clampi(light[2] + tone))
            c = base if (d1 - d0) > edge_px else dark
            k = 1.0 + max(0.0, min(1.0, (d1 - d0) / 3.0)) * 0.06   # 石面内侧微凸
            put(cv, x, y, shade(c, k))


def speckle(cv, rnd, n, color, box=1):
    for _ in range(n):
        x, y = rnd.randrange(S), rnd.randrange(S)
        for dy in range(box):
            for dx in range(box):
                put(cv, x + dx, y + dy, color)


def bricks(cv, rnd, mortar, brick, moss=None):
    """石砖：横向砖缝 + 隔行错缝。砖高 S/4、砖宽 S/2（32→8/16，16→4/8）。"""
    row_h = px(8)
    brick_w = px(16)
    tone_fill(cv, rnd, brick, 12)
    for y in range(S):
        for x in range(S):
            row = y // row_h
            off = (row % 2) * (brick_w // 2)
            if (y % row_h == 0) or ((x + off) % brick_w == 0):
                put(cv, x, y, mortar)
    for row in range(0, S, row_h):
        off = ((row // row_h) % 2) * (brick_w // 2)
        for col in range(-brick_w, S + brick_w, brick_w):
            tone = rnd.randint(-14, 14)
            for y in range(row + 1, min(S, row + row_h)):
                for x in range(col + off + 1, min(S, col + off + brick_w)):
                    c = get(cv, x, y)
                    put(cv, x, y, (clampi(c[0] + tone), clampi(c[1] + tone), clampi(c[2] + tone)), c[3])
    if moss is not None:
        for _ in range(ct(90)):
            x, y = rnd.randrange(S), rnd.randrange(S)
            if rnd.random() < 0.6:   # 苔藓偏好砖的上沿
                y = (y // row_h) * row_h + rnd.choice([0, 1, min(2, row_h - 1), row_h - 1])
            put(cv, x, y % S, (clampi(moss[0] + rnd.randint(-14, 14)),
                               clampi(moss[1] + rnd.randint(-18, 18)),
                               clampi(moss[2] + rnd.randint(-14, 14))))


def radial_rings(cv, rnd, light, dark):
    """原木横截面年轮：环距 S/12（最小 2px，16px 上再密就看不清了）。"""
    cx = cy = S / 2.0
    period = max(2.0, S / 12.0)
    bark = S * 0.44
    for y in range(S):
        for x in range(S):
            d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            c = light if int(d / period) % 2 == 0 else dark
            k = 1.02 - d / (S * 0.95)
            put(cv, x, y, shade(c, max(0.82, k)))
    for y in range(S):
        for x in range(S):
            d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            if d > bark:   # 外圈树皮
                c = get(cv, x, y)
                put(cv, x, y, shade((c[0], c[1], c[2]), 0.72))


# ============================================================
# 各材质的画法
# ============================================================
def tex_stone(rnd):
    cv = canvas((110, 110, 112))
    voronoi_stones(cv, rnd, (86, 86, 88), (150, 150, 152), rough=12, edge_px=1.0)
    speckle(cv, rnd, ct(40), (70, 70, 72))
    speckle(cv, rnd, ct(26), (176, 176, 178))
    return cv


def tex_dirt(rnd):
    cv = canvas((132, 96, 66))
    noise_fill(cv, rnd, (134, 97, 67), 13)
    speckle(cv, rnd, ct(56), (104, 72, 48))
    speckle(cv, rnd, ct(34), (152, 114, 80))
    speckle(cv, rnd, ct(6), (146, 132, 116))
    return cv


def tex_grass_top(rnd):
    cv = canvas((92, 158, 62))
    noise_fill(cv, rnd, (94, 160, 64), 16)
    for _ in range(ct(140)):   # 草叶：短竖条
        x, y = rnd.randrange(S), rnd.randrange(S)
        hs = [1, 1, 2] if S <= 16 else [1, 1, 2, 2, 3]
        h = rnd.choice(hs)
        k = rnd.uniform(0.78, 1.18)
        for i in range(h):
            c = get(cv, x, y + i)
            put(cv, x, y + i, shade((c[0], c[1], c[2]), k))
    speckle(cv, rnd, ct(24), (74, 134, 50))
    speckle(cv, rnd, ct(16), (126, 190, 88))
    return cv


def tex_grass_side(rnd):
    cv = tex_dirt(random.Random(rnd.randrange(1 << 30)))
    top = tex_grass_top(rnd)
    jitter = max(1, px(2))
    depth0 = max(2, int(round(S * 0.28)))     # 32→9，16→4
    for x in range(S):
        depth = depth0 + rnd.randint(-jitter, jitter)
        for y in range(depth):
            put(cv, x, y, top[y % S][x])
        if rnd.random() < 0.45 and depth < S:   # 草叶垂下 1px
            c = top[0][x]
            put(cv, x, depth, shade((c[0], c[1], c[2]), 0.86))
    return cv


def tex_ash(rnd):
    cv = canvas((92, 90, 88))
    tone_fill(cv, rnd, (92, 90, 88), 18)
    for _ in range(ct(26)):   # 灰烬团块
        x, y = rnd.randrange(S), rnd.randrange(S)
        r = rnd.randint(1, px(4))
        c = (rnd.randint(70, 84), rnd.randint(68, 82), rnd.randint(66, 80))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r:
                    put(cv, x + dx, y + dy, c)
    speckle(cv, rnd, ct(34), (150, 148, 146))
    speckle(cv, rnd, ct(18), (56, 54, 52))
    return cv


def tex_wool(rnd):
    cv = canvas((238, 236, 230))
    noise_fill(cv, rnd, (238, 236, 230), 8)
    for _ in range(ct(90)):   # 一圈圈纤维
        x, y = rnd.randrange(S), rnd.randrange(S)
        ln = rnd.randint(px(3), max(px(3), px(6)))
        horiz = rnd.random() < 0.5
        c = (rnd.randint(206, 226), rnd.randint(204, 224), rnd.randint(198, 218))
        for i in range(ln):
            put(cv, x + (i if horiz else 0), y + (0 if horiz else i), c)
    speckle(cv, rnd, ct(20), (252, 252, 250))
    return cv


def tex_birch_bark(rnd):
    cv = canvas((216, 214, 204))
    noise_fill(cv, rnd, (214, 212, 202), 9)
    for _ in range(ft(26)):   # 竖向浅纹
        x, y = rnd.randrange(S), rnd.randrange(S)
        for i in range(rnd.randint(px(4), max(px(4), px(10)))):
            put(cv, x, y + i, (196, 194, 184))
    for _ in range(ft(18)):   # 横向黑斑（桦树特征）
        x, y = rnd.randrange(S), rnd.randrange(S)
        for i in range(rnd.randint(px(2), max(px(2), px(5)))):
            put(cv, x + i, y, (54, 52, 50))
        if rnd.random() < 0.5:
            put(cv, x + 1, y + 1, (74, 72, 70))
    speckle(cv, rnd, ct(14), (232, 230, 220))
    return cv


def tex_birch_top(rnd):
    cv = canvas((198, 190, 168))
    radial_rings(cv, rnd, (206, 198, 176), (176, 166, 144))
    return cv


def tex_oak_bark(rnd):
    cv = canvas((104, 76, 50))
    noise_fill(cv, rnd, (104, 76, 50), 10)
    for _ in range(ft(30)):   # 竖向深沟
        x, y = rnd.randrange(S), rnd.randrange(S)
        for i in range(rnd.randint(px(6), max(px(6), px(14)))):
            c = get(cv, x, y + i)
            put(cv, x, y + i, shade((c[0], c[1], c[2]), 0.72))
    speckle(cv, rnd, ct(24), (132, 100, 70))
    return cv


def tex_oak_top(rnd):
    cv = canvas((168, 134, 96))
    radial_rings(cv, rnd, (176, 142, 102), (140, 108, 74))
    return cv


def tex_leaves(rnd, base, holes=0.065):
    """树叶：铺满不透明叶簇，最后只挖零散透光孔（成片挖就成了破网）。
    16px 上孔与暗缝要同时收敛：孔按面积缩后仍是 1px 一颗，聚在一起就是黑斑，
    所以孔占比降到 6% 上下、暗缝用 0.78 而不是 0.72（16px 的暗部看着更黑）。"""
    cv = canvas(base, 0)
    dark = shade(base, 0.78 if S <= 16 else 0.72)
    light = shade(base, 1.18)
    rad_choices = [1, 1, 2] if S <= 16 else [1, 1, 1, 2]
    for _ in range(ct(240)):
        x, y = rnd.randrange(S), rnd.randrange(S)
        r = rnd.choice(rad_choices)
        if rnd.random() < 0.26:
            c = light
        elif rnd.random() < 0.45:
            c = dark
        else:
            c = base
        c = (clampi(c[0] + rnd.randint(-10, 10)), clampi(c[1] + rnd.randint(-10, 10)),
             clampi(c[2] + rnd.randint(-10, 10)))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r + 1:
                    put(cv, x + dx, y + dy, c)
    for _ in range(ct(26)):   # 叶簇之间的暗缝
        x, y = rnd.randrange(S), rnd.randrange(S)
        ln = rnd.randint(2, max(2, px(4)))
        horiz = rnd.random() < 0.5
        for i in range(ln):
            put(cv, x + (i if horiz else 0), y + (0 if horiz else i), dark)
    # 补底：叶簇是随机撒的，16px 上数量不够会漏出空洞（看着像黑斑）。
    # 这里把还没画到的像素填成底色，之后只挖「故意留的透光孔」。
    for y in range(S):
        for x in range(S):
            if cv[y][x][3] == 0:
                t = rnd.randint(-8, 8)
                cv[y][x] = [clampi(base[0] + t), clampi(base[1] + t), clampi(base[2] + t), 255]
    for _ in range(int(S * S * holes)):   # 透光孔
        x, y = rnd.randrange(S), rnd.randrange(S)
        cv[y][x][3] = 0
    return cv


def tex_sand(rnd):
    """沙子：16px 上原来那套接近白纸（220 底 + ±12 噪声），压暗一档、加大颗粒反差。"""
    base = (206, 192, 142) if S <= 16 else (220, 208, 160)
    cv = canvas(base)
    noise_fill(cv, rnd, base, 14)
    speckle(cv, rnd, ct(60), (176, 160, 112))
    speckle(cv, rnd, ct(30), (232, 220, 176))
    return cv


def tex_gravel(rnd, base, light, dark, pebbles=70, rmax=2):
    """碎石：每个石子只整体加一个 tone，不各通道乱抖（否则发紫发粉）。
    石子半径按比例缩；16px 上 rmax 落回 1~2，靠数量把面铺满。"""
    cv = canvas(base)
    tone_fill(cv, rnd, base, 8)
    rmax = max(1, int(round(rmax * S / 32.0)))
    for _ in range(ct(pebbles)):
        x, y = rnd.randrange(S), rnd.randrange(S)
        r = rnd.randint(1, rmax)
        c = light if rnd.random() < 0.55 else dark
        t = rnd.randint(-12, 12)
        c = (clampi(c[0] + t), clampi(c[1] + t), clampi(c[2] + t))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r + 1:
                    put(cv, x + dx, y + dy, c)
    speckle(cv, rnd, ct(18), dark)
    speckle(cv, rnd, ct(10), light)
    return cv


def tex_obsidian(rnd):
    cv = canvas((26, 22, 34))
    noise_fill(cv, rnd, (26, 22, 34), 7)
    for _ in range(ft(16)):   # 紫色玻璃光泽条
        x, y = rnd.randrange(S), rnd.randrange(S)
        ln = rnd.randint(px(3), max(px(3), px(8)))
        slant = rnd.choice([-1, 0, 1])
        c = (rnd.randint(58, 84), rnd.randint(36, 56), rnd.randint(96, 128))
        for i in range(ln):
            put(cv, x + i, y + slant * i, c)
    speckle(cv, rnd, ct(8), (150, 120, 200))
    return cv


def tex_starstone(rnd):
    cv = canvas((52, 44, 76))
    voronoi_stones(cv, rnd, (38, 32, 58), (72, 62, 100), rough=10, edge_px=1.0)
    for _ in range(ft(9)):   # 星点：中心亮、四邻青
        x, y = rnd.randrange(S), rnd.randrange(S)
        put(cv, x, y, (210, 240, 255))
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            put(cv, x + dx, y + dy, (110, 200, 230))
    speckle(cv, rnd, ct(14), (128, 200, 232))
    return cv


def tex_mossy_brick(rnd, diagonal=False):
    cv = canvas((118, 118, 114))
    if diagonal:
        band_w = max(2, px(4))   # 斜纹条带宽度，32→4，16→2
        for y in range(S):
            for x in range(S):
                c = (86, 126, 66) if ((x + y) // band_w) % 2 == 0 else (140, 138, 132)
                t = rnd.randint(-10, 10)
                put(cv, x, y, (clampi(c[0] + t), clampi(c[1] + t), clampi(c[2] + t)))
        speckle(cv, rnd, ct(30), (72, 96, 56))
        return cv
    bricks(cv, rnd, (86, 88, 84), (126, 126, 122), moss=(84, 116, 62))
    speckle(cv, rnd, ct(30), (70, 100, 56))
    return cv


def tex_grass_path(rnd):
    cv = tex_dirt(rnd)
    top = tex_grass_top(random.Random(rnd.randrange(1 << 30)))
    inner = S * 0.34
    keep = (0.30, 0.12) if S <= 16 else (0.55, 0.16)   # 16px 上草斑要更少，否则整块像迷彩
    for y in range(S):
        for x in range(S):
            d = math.hypot(x + 0.5 - S / 2, y + 0.5 - S / 2)
            if rnd.random() < (keep[0] if d > inner else keep[1]):
                put(cv, x, y, top[y % S][x])
    speckle(cv, rnd, ct(16), (120, 120, 118))
    return cv


def tex_stone_wall(rnd):
    cv = canvas((122, 122, 118))
    bricks(cv, rnd, (88, 88, 84), (132, 132, 128))
    speckle(cv, rnd, ct(26), (104, 104, 100))
    speckle(cv, rnd, ct(18), (154, 154, 150))
    return cv


def tex_ice(rnd, base, deep):
    cv = canvas(base)
    noise_fill(cv, rnd, base, 10)
    for _ in range(ft(9)):   # 斜切面
        x, y = rnd.randrange(S), rnd.randrange(S)
        ln = rnd.randint(px(4), max(px(4), px(10)))
        slope = rnd.choice([-1, 1])
        c = deep if rnd.random() < 0.5 else (232, 246, 255)
        for i in range(ln):
            put(cv, x + i, y + slope * (i // 2), c)
    for _ in range(ft(12)):   # 高光点
        x, y = rnd.randrange(S), rnd.randrange(S)
        put(cv, x, y, (245, 252, 255))
        put(cv, x + 1, y, (214, 238, 255))
    return cv


def tex_cobble_path(rnd):
    """石子路：石子要读得出来（16px 上原来糊成一团灰），所以石子更亮、明暗差更大、
    数量减少，底下泥土的颗粒也收敛。"""
    cv = tex_dirt(random.Random(rnd.randrange(1 << 30)))
    if S <= 16:
        noise_fill(cv, rnd, (128, 94, 64), 8)
    r0, r1 = px(2.2), max(px(2.2) + 1, px(3.4))
    spots = [(rnd.uniform(0, S), rnd.uniform(0, S),
              rnd.uniform(r0, r1), rnd.randint(-18, 20)) for _ in range(ft(14))]
    stone_base = 162 if S <= 16 else 150
    for y in range(S):
        for x in range(S):
            best = None
            for (sx, sy, r, tone) in spots:
                dx, dy = wdist(x + 0.5, y + 0.5, sx, sy)
                d = math.hypot(dx, dy)
                if d < r and (best is None or d < best[1]):
                    best = (tone, d, r)
            if best is not None:
                tone, d, r = best
                k = 1.0 - (d / max(1.0, r)) * 0.22
                c = shade((clampi(stone_base + tone), clampi(stone_base - 2 + tone),
                           clampi(stone_base - 4 + tone)), k)
                put(cv, x, y, c)
    speckle(cv, rnd, ct(14), (108, 108, 106))
    return cv


# ============================================================
# 方块 → 面
# 面序（引擎内容面序）：0 顶 / 1 底 / 2 前 / 3 后 / 4 左 / 5 右
# ============================================================
def build_textures():
    """返回 [(方块id, 名字, [面图...])]，面图按 ref 顺序（同图只存一份）。"""
    out = []
    r = random.Random

    def one(bid, name, fn, seed):
        out.append((bid, name, [fn(r(seed))]))

    def multi(bid, name, faces):
        out.append((bid, name, faces))

    one('block1', '原石', tex_stone, 1001)
    one('block2', '土块', tex_dirt, 1002)
    multi('block3', '草方块',
          [tex_grass_top(r(1031)), tex_dirt(r(1032)), tex_grass_side(r(1033))])
    one('block4', '地星基石', tex_starstone, 1004)
    one('block5', '黑耀石', tex_obsidian, 1005)
    one('block6', '羊毛', tex_wool, 1006)
    multi('block7', '白杨木',
          [tex_birch_top(r(1071)), tex_birch_top(r(1072)), tex_birch_bark(r(1073))])
    one('block8', '白杨木树叶', lambda rn: tex_leaves(rn, (96, 168, 66)), 1008)
    one('block9', '草木灰', tex_ash, 1009)
    multi('block10', '果木',
          [tex_oak_top(r(1101)), tex_oak_top(r(1102)), tex_oak_bark(r(1103))])
    one('block11', '果木树叶', lambda rn: tex_leaves(rn, (78, 140, 54), 0.055), 1011)
    one('block12', '沙子', tex_sand, 1012)
    one('block13', '碎石头1', lambda rn: tex_gravel(rn, (146, 144, 140), (176, 174, 170),
                                                   (112, 110, 106), 80, 2), 1013)
    one('block14', '碎石头2', lambda rn: tex_gravel(rn, (104, 102, 100), (140, 138, 134),
                                                   (72, 70, 68), 90, 2), 1014)
    one('block16', '苔藓墙', lambda rn: tex_mossy_brick(rn, False), 1016)
    one('block17', '斜文苔藓墙', lambda rn: tex_mossy_brick(rn, True), 1017)
    one('block18', '草路', tex_grass_path, 1018)
    one('block22', '石墙', tex_stone_wall, 1022)
    one('block23', '冰晶方块', lambda rn: tex_ice(rn, (176, 214, 236), (132, 176, 206)), 1023)
    one('block24', '冰双', lambda rn: tex_ice(rn, (128, 176, 214), (86, 134, 176)), 1024)
    one('block29', '石子路', tex_cobble_path, 1029)
    return out


# ============================================================
# 落盘
# ============================================================
MOD_LUA = """-- Vastbox 模组清单：{n}×{n} 内置方块贴图
-- 只覆盖引擎内置方块的贴图，不新增任何 ID、不改逻辑。
-- 模组是统称，不写 type（见 想法.md §10）。
id      = "{iid}"
name    = "{n}×{n} 内置方块贴图"
version = "1.0"
desc    = "把有名字的内置方块换成 {n}×{n} 像素贴图（{cnt} 个方块，无名字的跳过）"
"""


def write_faces_txt(path, refs, res):
    lines = ['6']
    for f in range(6):
        lines.append('%d %d %d' % (f, res, refs[f]))
    with open(path, 'w', encoding='utf-8', newline='\n') as fp:
        fp.write('\n'.join(lines) + '\n')


def preview(blocks, scale, cols, path):
    gap = 3
    rows_n = (len(blocks) + cols - 1) // cols
    cell = S * scale
    W = cols * cell + (cols + 1) * gap
    H = rows_n * cell + (rows_n + 1) * gap
    img = [[[26, 28, 32, 255] for _ in range(W)] for _ in range(H)]
    for i, (_bid, _name, faces) in enumerate(blocks):
        cx = gap + (i % cols) * (cell + gap)
        cy = gap + (i // cols) * (cell + gap)
        cv = faces[0]
        for y in range(cell):
            for x in range(cell):
                p = cv[y // scale][x // scale]
                a = p[3] / 255.0
                bg = img[cy + y][cx + x]
                img[cy + y][cx + x] = [int(p[0] * a + bg[0] * (1 - a)),
                                       int(p[1] * a + bg[1] * (1 - a)),
                                       int(p[2] * a + bg[2] * (1 - a)), 255]
    write_png(path, img)


def main():
    global S
    args = [a for a in sys.argv[1:]]
    out = None
    if '--size' in args:
        i = args.index('--size')
        S = int(args[i + 1])
        del args[i:i + 2]
    if args:
        out = args[0]
    if S < 8 or S > 64:
        print('size 只支持 8~64（16 是常用档）')
        return 2

    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    if out is None:
        out = os.path.join(root, '0-Release', 'userdata', 'mods', '%dx_内置方块贴图' % S)
    tex_root = os.path.join(out, 'textures', 'blocks')

    blocks = build_textures()
    for bid, _name, faces in blocks:
        d = os.path.join(tex_root, bid)
        os.makedirs(d, exist_ok=True)
        for i, cv in enumerate(faces):
            write_png(os.path.join(d, 'f%d.png' % i), cv)
        refs = ([0, 0, 0, 0, 0, 0] if len(faces) == 1 else
                [0, 1, 2, 2, 2, 2] if len(faces) == 3 else
                [min(f, len(faces) - 1) for f in range(6)])
        write_faces_txt(os.path.join(d, 'faces.txt'), refs, S)
        print('%-9s %-8s faces=%d refs=%s' % (bid, _name, len(faces), refs))

    with open(os.path.join(out, 'mod.lua'), 'w', encoding='utf-8', newline='\n') as fp:
        fp.write(MOD_LUA.format(n=S, iid='%dx_inner' % S, cnt=len(blocks)))
    preview(blocks, max(4, 256 // S), 6, os.path.join(out, '预览.png'))
    print('done: %d blocks @ %dx%d -> %s' % (len(blocks), S, S, out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
