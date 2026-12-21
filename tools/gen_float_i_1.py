# -*- coding: utf-8 -*-
"""把背包窗(920x510)的布局一比一生成到 float_i_1 页面(1920x1080 画板, 居中偏移 500,285)。
只产出页面 lua 数据文件，不改任何 C++/业务 lua。"""
import os, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
W, H = 920.0, 510.0
OX, OY = (1920.0 - W) / 2.0, (1080.0 - H) / 2.0

corner = 0.018 * W

tabW, tabH, tabGap = 0.114 * W, 0.114 * H, 0.0035 * H
tabX, tabY = 0.007 * W, 0.129 * H
panelTop, panelH = 0.107 * H, 0.623 * H
panelA = (0.129 * W, panelTop, 0.379 * W, panelH)
panelB = (0.519 * W, panelTop, 0.386 * W, panelH)

ipad = 0.012 * W
aIn = (panelA[0] + ipad, panelA[1] + ipad, panelA[2] - 2 * ipad, panelA[3] - 2 * ipad)
modelW = 0.493 * aIn[2]
modelX = aIn[0] + (aIn[2] - modelW) / 2.0
model = (modelX, panelA[1] + 0.222 * panelH, modelW, 0.695 * panelH)
pill = (modelX, panelA[1] + 0.044 * panelH, modelW, 0.104 * panelH)
eqSide = 0.176 * panelH
eqTop = panelA[1] + 0.217 * panelH
eqGap = 0.013 * panelH

padX = 0.050 * panelB[2]
gridW = panelB[2] - 2 * padX
gGap = 0.010 * panelB[2]
packLabel = (panelB[0] + padX, panelB[1] + 0.020 * panelH, gridW, panelH * 0.110)
gridTop = panelB[1] + 0.130 * panelH
gridAreaH = (panelB[1] + panelH * 0.970) - gridTop
byCols = (gridW - 5 * gGap) / 6.0
byRows = (gridAreaH - 4 * gGap) / 5.0
gSlot = min(byCols, byRows)
pitch = gSlot + gGap
viewRight = panelB[0] + panelB[2] - padX * 0.30
gridView = (panelB[0] + padX, gridTop, viewRight - (panelB[0] + padX), gridAreaH)

bar = (0.121 * W, 0.756 * H, 0.786 * W, 0.177 * H)
bPad = 0.008 * W
hotW = 9.0 * gSlot + 8.0 * gGap
btnH = bar[3] - 2.0 * (0.008 * H)
avail = bar[2] - hotW - 2 * bPad - 2 * (0.006 * W)
btnW = min(btnH * 1.10, avail * 0.5)
btnY = bar[1] + (bar[3] - btnH) / 2.0
hotY = bar[1] + (bar[3] - gSlot) / 2.0
funcBtn = (bar[0] + bPad, btnY, btnW, btnH)
closeBtn = (bar[0] + bar[2] - bPad - btnW, btnY, btnW, btnH)
hotX = bar[0] + (bar[2] - hotW) / 2.0

BLACK40 = "c:0.000,0.000,0.000,0.400"
GHOST = "c:0.000,0.000,0.000,0.080"
CELL = "c:0.500,0.500,0.500,0.250"
WHITE = "c:1.000,1.000,1.000,0.920"


def fmt(v):
    s = f"{float(v):.3f}".rstrip("0").rstrip(".")
    return s if s else "0"


def lua_rect(r):
    return "{ %s, %s, %s, %s }" % (fmt(r[0] + OX), fmt(r[1] + OY), fmt(r[2]), fmt(r[3]))


layers = []
seq = [0]


def shape(name, r, rnd, tint):
    seq[0] += 1
    layers.append(
        '  { name = "%s", id = %d, type = "shape", rect = %s,\n'
        '    tint = "%s", shape = "square", sides = 6, round = %s, aa = true }'
        % (name, seq[0], lua_rect(r), tint, fmt(rnd))
    )


def control(name, r, ctl, label):
    seq[0] += 1
    layers.append(
        '  { name = "%s", id = %d, type = "control", rect = %s,\n'
        '    ctl = "%s", label = "%s", params = { label = "%s" } }'
        % (name, seq[0], lua_rect(r), ctl, label, label)
    )


def text(name, r, s, size, align_h):
    seq[0] += 1
    layers.append(
        '  { name = "%s", id = %d, type = "text", rect = %s,\n'
        '    tint = "c:1,1,1,1", text = "%s", size = %s, weight = 400,\n'
        '    color = "%s", alignH = %d, alignV = 1, autoSize = 1, textType = 0 }'
        % (name, seq[0], lua_rect(r), s, fmt(size), WHITE, align_h)
    )


shape("底板", (0, 0, W, H), corner / H, BLACK40)
control("页签-背包", (tabX, tabY, tabW, tabH), "button", "背包")
control("页签-制造", (tabX, tabY + tabH + tabGap, tabW, tabH), "button", "制造")
shape("面板-玩家信息", panelA, corner / panelH, BLACK40)
shape("面板-背包", panelB, corner / panelH, BLACK40)
shape("玩家ID胶囊", pill, 0.5, BLACK40)
shape("3D模型区", model, corner / model[3], BLACK40)
for i in range(3):
    y = eqTop + i * (eqSide + eqGap)
    shape("装备槽-左%d" % (i + 1), (aIn[0], y, eqSide, eqSide), 0.12, BLACK40)
for i in range(3):
    y = eqTop + i * (eqSide + eqGap)
    shape("装备槽-右%d" % (i + 1), (aIn[0] + aIn[2] - eqSide, y, eqSide, eqSide), 0.12, BLACK40)
shape("背包标题区", packLabel, corner / packLabel[3], GHOST)
shape("网格视口", gridView, corner / gridView[3], GHOST)
for row in range(5):
    for col in range(6):
        n = row * 6 + col + 1
        shape("格-%02d" % n, (gridView[0] + col * pitch, gridView[1] + row * pitch, gSlot, gSlot), 0.12, CELL)
shape("底部栏", bar, corner / bar[3], BLACK40)
control("按钮-功能", funcBtn, "button", "功能")
control("按钮-关闭", closeBtn, "button", "关闭")
for i in range(9):
    shape("快捷格-%d" % (i + 1), (hotX + i * pitch, hotY, gSlot, gSlot), 0.12, CELL)

text("文本-玩家ID", pill, "玩家ID", 34, 1)
text("文本-背包标题", packLabel, "背包", 26, 0)


doc = (
    '-- 由 tools/gen_float_i_1.py 生成：背包窗布局副本（画板 1920x1080，居中）\n'
    "return {\n"
    '  id = "float_i_1",\n'
    '  name = "悬浮窗 1",\n'
    "  version = 1,\n"
    "  size = { 1920, 1080 },\n"
    "  layers = {\n"
    + ",\n".join(layers)
    + "\n  },\n}\n"
)

out_mid = ROOT / "tools" / "float_i_1.generated.lua"
out_mid.write_text(doc, encoding="utf-8", newline="\n")

for d in ("0-Release", "build"):
    target = ROOT / d / "userdata" / "mods" / "pages" / "float_i_1.lua"
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.exists() and target.stat().st_size > 200:
        bak = target.parent / "float_i_1.lua.bak"
        target.replace(bak)
    target.write_text(doc, encoding="utf-8", newline="\n")
    print("wrote", target, target.stat().st_size, "B")

print("layers =", len(layers), "mid =", out_mid.stat().st_size, "B")
print("checks: panelA", [round(v, 2) for v in panelA], "slot", round(gSlot, 3), "pitch", round(pitch, 3))



