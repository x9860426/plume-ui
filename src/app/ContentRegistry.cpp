// ============================================================
// 内容注册表实现（字段含义见 ContentRegistry.h 与 engine/blocks/README.md）
// 数据来源：<exe>/engine/blocks/*.lua、<exe>/engine/items/*.lua
// ============================================================
#include "ContentRegistry.h"
#include "core/Text.h"

#include "FaceTextures.h"      // texDirRel()：贴图存储目录的单点（列表缩略图兜底扫描也走它）
#include "core/Assets.h"
#include "core/Log.h"
#include "platform/iface/IFileSystem.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <unordered_map>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace ui {
namespace content {

namespace {

const char* kBlockDir     = "engine/blocks";
const char* kItemDir      = "engine/items";
const char* kBlock3DDir   = "engine/3dblocks";
const char* kBlockIconDir = "engine/icons/blocks";
const char* kItemIconDir  = "engine/icons/items";
const char* kBlock3DIconDir = "engine/icons/3dblocks";

using Head = std::vector<std::pair<std::string, std::string>>;

std::string trimCopy(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (unsigned char)s[b] <= ' ') b++;
    while (e > b && (unsigned char)s[e - 1] <= ' ') e--;
    return s.substr(b, e - b);
}

plat::IFileSystem* fs() {
    static plat::IFileSystem* s_fs = nullptr;
    if (!s_fs) s_fs = plat::createFileSystem();
    return s_fs;
}

// 解析一个 lua：heads = `--@key value`（按行序），tail = 脚本区原文
bool parseLua(const std::string& relPath, Head& heads, std::string& tail) {
    heads.clear();
    tail.clear();
    std::string text;
    if (!readFileUtf8(assetPath(relPath.c_str()).c_str(), text)) return false;

    bool inTail = false;
    size_t i = 0;
    while (i < text.size()) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(i, e - i);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        i = e + 1;

        if (!inTail && line.size() >= 3 && line[0] == '-' && line[1] == '-' && line[2] == '@') {
            size_t sp = line.find(' ', 3);
            std::string key = (sp == std::string::npos) ? line.substr(3) : line.substr(3, sp - 3);
            std::string val = (sp == std::string::npos) ? std::string() : trimCopy(line.substr(sp + 1));
            heads.emplace_back(key, val);
        } else {
            inTail = true;
            tail += line;
            tail += '\n';
        }
    }
    return true;
}

std::string headStr(const Head& h, const char* key, const std::string& def = std::string()) {
    for (const auto& kv : h) if (kv.first == key) return kv.second;
    return def;
}

int headInt(const Head& h, const char* key, int def) {
    for (const auto& kv : h) if (kv.first == key) return (int)strtol(kv.second.c_str(), nullptr, 10);
    return def;
}

float headFloat(const Head& h, const char* key, float def) {
    for (const auto& kv : h) if (kv.first == key) return (float)strtod(kv.second.c_str(), nullptr);
    return def;
}

void headFloats(const Head& h, const char* key, float* out, int n) {
    for (const auto& kv : h) {
        if (kv.first != key) continue;
        const char* p = kv.second.c_str();
        for (int i = 0; i < n; i++) {
            char* end = nullptr;
            out[i] = (float)strtod(p, &end);
            if (end == p) break;
            p = end;
        }
        return;
    }
}

void headInts(const Head& h, const char* key, int* out, int n) {
    for (const auto& kv : h) {
        if (kv.first != key) continue;
        const char* p = kv.second.c_str();
        for (int i = 0; i < n; i++) {
            char* end = nullptr;
            out[i] = (int)strtol(p, &end, 10);
            if (end == p) break;
            p = end;
        }
        return;
    }
}

std::string defaultBlockTail() {
    return "-- 方块脚本（onPlace / onBreak / onUpdate 由引擎在对应时机调用）\n"
           "function onPlace(x, y, z)\nend\n\n"
           "function onBreak(x, y, z)\nend\n\n"
           "function onUpdate(x, y, z, dt)\nend\n";
}

std::string defaultItemTail() {
    return "-- 道具脚本\n"
           "function onUse(x, y, z)\nend\n\n"
           "function onEquip()\nend\n\n"
           "function onDrop()\nend\n";
}

std::string defaultBlock3DTail() {
    return "-- 3D方块脚本\n"
           "function onUse(x, y, z)\nend\n\n"
           "function onEquip()\nend\n\n"
           "function onDrop()\nend\n";
}

std::string stemOf(const std::string& name) {
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".lua") == 0)
        return name.substr(0, name.size() - 4);
    return name;
}

// 绝对路径 → 文件名（ui::listFiles 返回的是绝对路径，注册表只要名字）
std::string fileNameOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos) ? path : path.substr(slash + 1);
}

// "tool_10" 与 "tool_2" 按自然序（拆「前缀 + 尾部数字」比较），否则字典序会把 10 排到 2 前面
void splitId(const std::string& id, std::string& pre, int& num) {
    size_t i = id.size();
    while (i > 0 && std::isdigit((unsigned char)id[i - 1])) i--;
    pre = id.substr(0, i);
    num = (i < id.size()) ? (int)strtol(id.c_str() + i, nullptr, 10) : -1;
}

bool naturalLess(const std::string& a, const std::string& b) {
    std::string pa, pb;
    int na = 0, nb = 0;
    splitId(a, pa, na);
    splitId(b, pb, nb);
    if (pa != pb) return pa < pb;
    if (na != nb) return na < nb;
    return a < b;
}

std::string iconCandidate(const char* dir, const std::string& id);   // 定义在文件后部

// 一份 blocks/*.lua 的 --@ 头 → BlockEntry（scanBlocks 与 loadBlockFrom 共用，
// 字段口径只写一处；新增 --@ 字段只改这里）
void fillBlockFromHeads(const Head& h, const std::string& tail,
                        const std::string& stem, BlockEntry& b) {
    b = BlockEntry{};
    b.id   = headStr(h, "block");
    if (b.id.empty()) b.id = stem;
    b.name = headStr(h, "name", b.id);
    b.type = headStr(h, "type", u8"固体组");
    b.desc = headStr(h, "desc");
    b.icon = headStr(h, "icon");
    b.idnum   = headInt(h, "idnum", 0);
    headFloats(h, "color", b.color, 4);
    b.transparency = headInt(h, "transparency", 100);
    headFloats(h, "glowColor", b.glowColor, 3);
    b.glowRange    = headFloat(h, "glowRange", 0.0f);
    b.glowEnd      = headFloat(h, "glowEndIntensity", 0.20f);
    b.glowCurve    = headFloat(h, "glowCurvePower", 1.50f);
    b.glowFade     = headFloat(h, "glowFadeOffset", 1.00f);
    b.glowThrough  = headInt(h, "glowThrough", 0);
    b.glowMode     = headInt(h, "glowMode", 0);
    b.glowHandEmit = headInt(h, "glowHandEmit", 1);
    b.glowHandMode = headInt(h, "glowHandMode", 1);
    b.collision    = headInt(h, "physCollisionMode", 1);
    b.support      = headInt(h, "physSupportMode", 0);
    b.solidSpeed   = headFloat(h, "physSolidSpeed", 1.00f);
    b.solidInertia = headFloat(h, "physSolidInertia", 1.00f);
    b.replaceable  = headInt(h, "physReplaceable", 0);
    b.limitPlacementFace = headInt(h, "limitPlacementFace", 0);
    b.cullMode     = headInt(h, "cullMode", 0);
    b.liquidUp     = headFloat(h, "physLiquidUpSpeed", 0.70f);
    b.liquidFlow   = headFloat(h, "physLiquidFlowSpeed", 0.70f);
    b.liquidSink   = headFloat(h, "physLiquidSinkSpeed", 0.70f);
    b.liquidFlowDist = headInt(h, "physLiquidFlowDistance", 8);
    b.liquidFlowTime = headFloat(h, "physLiquidFlowTime", 1.00f);
    b.liquidPush     = headFloat(h, "physLiquidPush", 0.00f);
    b.liquidType        = headInt(h, "physLiquidType", 0);
    b.liquidFamily      = headInt(h, "physLiquidFamily", 0);
    b.liquidViscosity   = headInt(h, "physLiquidViscosity", 1);
    b.liquidRenewable   = headInt(h, "physLiquidRenewable", 1);
    b.floodable         = headInt(h, "physFloodable", 0);
    {
        // 两个跨方块引用：值是对方的 id（blockNN），空 = 没有
        std::string v;
        for (const auto& kv : h) {
            if (kv.first == "physLiquidFlowingBlock") v = kv.second;
        }
        b.liquidFlowingBlock = v;
        v.clear();
        for (const auto& kv : h) {
            if (kv.first == "physLiquidSourceBlock") v = kv.second;
        }
        b.liquidSourceBlock = v;
    }
    headInts(h, "faceRot", b.faceRot, 6);

    // tex 是 `top=a.png bottom=b.png ...` 的 k=v 列表
    std::string texLine;
    for (const auto& kv : h) if (kv.first == "tex") texLine = kv.second;
    {
        static const char* kSlots[6] = {"top", "bottom", "front", "back", "left", "right"};
        const char* p = texLine.c_str();
        while (*p) {
            while (*p == ' ') p++;
            const char* eq = strchr(p, '=');
            if (!eq) break;
            std::string name = trimCopy(std::string(p, eq - p));
            const char* v = eq + 1;
            const char* vEnd = v;
            while (*vEnd && *vEnd != ' ') vEnd++;
            std::string path = std::string(v, vEnd - v);
            for (int i = 0; i < 6; i++) if (name == kSlots[i]) b.tex[i] = path;
            p = vEnd;
        }
    }
    b.scriptTail = tail.empty() ? defaultBlockTail() : tail;
}

void scanBlocks(std::vector<BlockEntry>& out) {
    out.clear();
    // 一次扫贴图目录（存储目录单源：texDirRel()）：新存储是 <id>/f<面>.png（一面一目录），
    // 旧平铺 <id>_<res>_<ref>.png 只做兼容 —— 每个 id 取第一张当卡片缩略图兜底
    const std::string texRoot = texDirRel();
    std::unordered_map<std::string, std::string> texIcon;
    {
        std::vector<plat::FsEntry> tl;
        if (fs()->listDir(assetPath(texRoot.c_str()), tl)) {
            for (const plat::FsEntry& e : tl) {
                if (e.dir) {
                    // 新版：<id>/ 目录，挑 f0.png（没有就挑目录里任一 png）
                    if (e.name.empty() || e.name[0] == '_') continue;
                    std::vector<plat::FsEntry> fl;
                    if (!fs()->listDir(assetPath((texRoot + "/" + e.name).c_str()), fl))
                        continue;
                    std::string pick;
                    for (const plat::FsEntry& f : fl) {
                        if (f.dir || f.name.size() <= 4) continue;
                        if (f.name.compare(f.name.size() - 4, 4, ".png") != 0) continue;
                        if (pick.empty() || f.name == "f0.png") pick = f.name;
                        if (f.name == "f0.png") break;
                    }
                    if (!pick.empty())
                        texIcon[e.name] = texRoot + "/" + e.name + "/" + pick;
                    continue;
                }
                // 旧版平铺命名
                if (e.name.size() <= 4) continue;
                if (e.name.compare(e.name.size() - 4, 4, ".png") != 0) continue;
                size_t us = e.name.find('_');
                if (us == std::string::npos || us == 0) continue;
                const std::string id = e.name.substr(0, us);
                if (!texIcon.count(id))
                    texIcon[id] = texRoot + "/" + e.name;
            }
        }
    }
    // 读目录统一走 ui::listFiles（唯一入口，.lua 过滤在那里做）
    const std::vector<std::string> files = ui::listFiles(kBlockDir, ".lua", 0);
    for (const std::string& path : files) {
        const std::string name = fileNameOf(path);
        const std::string stem = stemOf(name);
        if (stem.empty() || stem[0] == '_') continue;      // _template / _registry 不注册

        Head h; std::string tail;
        if (!parseLua(std::string(kBlockDir) + "/" + name, h, tail)) continue;

        BlockEntry b;
        fillBlockFromHeads(h, tail, stem, b);
        // 图标：优先 --@icon（相对资源根），否则同名 png 在 engine/icons/blocks，
        // 再否则退回六面贴图里第一张有文件的（与 61 列表卡片缩略图同源）
        if (!b.icon.empty() && fs()->exists(assetPath(b.icon.c_str())))
            b.iconPath = b.icon;
        else
            b.iconPath = iconCandidate(kBlockIconDir, b.id);
        if (b.iconPath.empty()) {
            static const int kTexOrder[6] = {2, 0, 1, 3, 4, 5};   // 前/顶/底/后/左/右
            for (int k = 0; k < 6 && b.iconPath.empty(); k++) {
                const std::string& t = b.tex[kTexOrder[k]];
                if (!t.empty() && fs()->exists(assetPath(t.c_str()))) b.iconPath = t;
            }
        }
        if (b.iconPath.empty()) {
            auto it2 = texIcon.find(b.id);
            if (it2 != texIcon.end()) b.iconPath = it2->second;
        }
        out.push_back(std::move(b));
    }
    std::sort(out.begin(), out.end(), [](const BlockEntry& a, const BlockEntry& c) {
        if (a.idnum != c.idnum) return a.idnum < c.idnum;
        return naturalLess(a.id, c.id);
    });
}

// 把一份 items/*.lua 解析成 ItemEntry（scanItems 与 loadItemFrom 共用这一份，
// 字段口径只写一次；新增 --@ 字段只改这里）
bool parseItemFile(const std::string& relPath, const std::string& stem, ItemEntry& it) {
    Head h; std::string tail;
    if (!parseLua(relPath, h, tail)) return false;
    it = ItemEntry{};
    it.id   = headStr(h, "item");
    if (it.id.empty()) it.id = stem;
    it.name = headStr(h, "name", it.id);
    it.desc = headStr(h, "desc");
    headFloats(h, "color", it.color, 4);
    it.maxStack   = headInt(h, "maxStack", 64);
    it.type       = headInt(h, "type", 0);
    it.durability = headInt(h, "durability", 0);
    it.modelType  = headInt(h, "modelType", 0);
    it.useEffect  = headStr(h, "useEffect");
    headFloats(h, "handRot", it.handRot, 3);
    headFloats(h, "handOff", it.handOff, 3);
    it.handScale     = headFloat(h, "handScale", 2.00f);
    it.handFov       = headFloat(h, "handFov", 72.0f);
    it.handThickness = headFloat(h, "handThickness", 3.00f);
    it.handBump      = headInt(h, "handBumpMode", 1);
    it.handShading   = headInt(h, "handShadingMode", 0);
    it.modelPath     = headStr(h, "model");
    it.srcPath       = headStr(h, "srcImg");
    it.scriptTail    = tail.empty() ? defaultItemTail() : tail;
    it.iconPath      = iconCandidate(kItemIconDir, it.id);
    return true;
}

void scanItems(std::vector<ItemEntry>& out) {
    out.clear();
    // 读目录统一走 ui::listFiles（唯一入口，.lua 过滤在那里做）
    const std::vector<std::string> files = ui::listFiles(kItemDir, ".lua", 0);
    for (const std::string& path : files) {
        const std::string name = fileNameOf(path);
        const std::string stem = stemOf(name);
        if (stem.empty() || stem[0] == '_') continue;

        ItemEntry it;
        if (!parseItemFile(std::string(kItemDir) + "/" + name, stem, it)) continue;
        out.push_back(std::move(it));
    }
    std::sort(out.begin(), out.end(), [](const ItemEntry& a, const ItemEntry& c) {
        return naturalLess(a.id, c.id);
    });
}

// 一份 3dblocks/*.lua 的 --@ 头 → Block3DEntry（scanBlock3Ds 与 loadBlock3DFrom 共用）
void fillBlock3DFromHeads(const Head& h, const std::string& tail,
                          const std::string& stem, Block3DEntry& b3) {
    b3 = Block3DEntry{};
    b3.id   = headStr(h, "3dblock");
    if (b3.id.empty()) b3.id = stem;
    b3.name = headStr(h, "name", b3.id);
    b3.desc = headStr(h, "desc");
    headFloats(h, "color", b3.color, 4);
    b3.modelType = headInt(h, "modelType", 0);
    headFloats(h, "handRot", b3.handRot, 3);
    headFloats(h, "handOff", b3.handOff, 3);
    b3.handScale     = headFloat(h, "handScale", 1.00f);
    b3.handFov       = headFloat(h, "handFov", 72.0f);
    b3.handThickness = headFloat(h, "handThickness", 3.00f);
    b3.handBump      = headInt(h, "handBumpMode", 1);
    b3.handShading   = headInt(h, "handShadingMode", 0);
    b3.modelPath     = headStr(h, "model");
    b3.srcPath       = headStr(h, "srcImg");
    b3.scriptTail    = tail.empty() ? defaultBlock3DTail() : tail;
}

void scanBlock3Ds(std::vector<Block3DEntry>& out) {
    out.clear();
    // 读目录统一走 ui::listFiles（唯一入口，.lua 过滤在那里做）
    const std::vector<std::string> files = ui::listFiles(kBlock3DDir, ".lua", 0);
    for (const std::string& path : files) {
        const std::string name = fileNameOf(path);
        const std::string stem = stemOf(name);
        if (stem.empty() || stem[0] == '_') continue;

        Head h; std::string tail;
        if (!parseLua(std::string(kBlock3DDir) + "/" + name, h, tail)) continue;

        Block3DEntry b3;
        fillBlock3DFromHeads(h, tail, stem, b3);
        b3.iconPath = iconCandidate(kBlock3DIconDir, b3.id);
        out.push_back(std::move(b3));
    }
    std::sort(out.begin(), out.end(), [](const Block3DEntry& a, const Block3DEntry& c) {
        return naturalLess(a.id, c.id);
    });
}

std::vector<BlockEntry> g_blocks;
std::vector<ItemEntry>  g_items;
std::vector<Block3DEntry> g_block3ds;
bool g_blocksLoaded = false;
bool g_itemsLoaded  = false;
bool g_block3dsLoaded = false;
std::string g_scope;      // 写入作用域（空 = 内核），见 setWriteScope

std::string formatBlock(const BlockEntry& b) {
    std::string s;
    char buf[512];
    auto put = [&](const char* fmt, auto... args) {
        snprintf(buf, sizeof(buf), fmt, args...);
        s += buf;
    };

    put("--@block %s\n", b.id.c_str());
    put("--@idnum %d\n", b.idnum);
    put("--@name %s\n", b.name.c_str());
    put("--@type %s\n", b.type.c_str());
    put("--@desc %s\n", b.desc.c_str());
    if (!b.icon.empty()) put("--@icon %s\n", b.icon.c_str());
    put("--@color %.2f %.2f %.2f %.2f\n", b.color[0], b.color[1], b.color[2], b.color[3]);
    put("--@transparency %d\n", b.transparency);
    put("--@glowColor %.2f %.2f %.2f\n", b.glowColor[0], b.glowColor[1], b.glowColor[2]);
    put("--@glowRange %.2f\n", b.glowRange);
    put("--@glowEndIntensity %.2f\n", b.glowEnd);
    put("--@glowCurvePower %.2f\n", b.glowCurve);
    put("--@glowFadeOffset %.2f\n", b.glowFade);
    put("--@glowThrough %d\n", b.glowThrough);
    put("--@glowMode %d\n", b.glowMode);
    put("--@glowHandEmit %d\n", b.glowHandEmit);
    put("--@glowHandMode %d\n", b.glowHandMode);
    put("--@physCollisionMode %d\n", b.collision);
    put("--@physSupportMode %d\n", b.support);
    put("--@physSolidSpeed %.2f\n", b.solidSpeed);
    put("--@physSolidInertia %.2f\n", b.solidInertia);
    put("--@physReplaceable %d\n", b.replaceable);
    put("--@limitPlacementFace %d\n", b.limitPlacementFace);
    put("--@cullMode %d\n", b.cullMode);
    put("--@physLiquidUpSpeed %.2f\n", b.liquidUp);
    put("--@physLiquidFlowSpeed %.2f\n", b.liquidFlow);
    put("--@physLiquidSinkSpeed %.2f\n", b.liquidSink);
    put("--@physLiquidFlowDistance %d\n", b.liquidFlowDist);
    put("--@physLiquidFlowTime %.2f\n", b.liquidFlowTime);
    put("--@physLiquidPush %.2f\n", b.liquidPush);
    put("--@physLiquidType %d\n", b.liquidType);
    put("--@physLiquidFamily %d\n", b.liquidFamily);
    put("--@physLiquidFlowingBlock %s\n", b.liquidFlowingBlock.c_str());
    put("--@physLiquidSourceBlock %s\n", b.liquidSourceBlock.c_str());
    put("--@physLiquidViscosity %d\n", b.liquidViscosity);
    put("--@physLiquidRenewable %d\n", b.liquidRenewable);
    put("--@physFloodable %d\n", b.floodable);
    put("--@faceRot %d %d %d %d %d %d\n",
        b.faceRot[0], b.faceRot[1], b.faceRot[2], b.faceRot[3], b.faceRot[4], b.faceRot[5]);
    put("--@tex top=%s bottom=%s front=%s back=%s left=%s right=%s\n",
        b.tex[0].c_str(), b.tex[1].c_str(), b.tex[2].c_str(),
        b.tex[3].c_str(), b.tex[4].c_str(), b.tex[5].c_str());
    s += b.scriptTail;
    return s;
}

std::string formatItem(const ItemEntry& it) {
    std::string s;
    char buf[512];
    auto put = [&](const char* fmt, auto... args) {
        snprintf(buf, sizeof(buf), fmt, args...);
        s += buf;
    };
    put("--@item %s\n", it.id.c_str());
    put("--@name %s\n", it.name.c_str());
    put("--@desc %s\n", it.desc.c_str());
    put("--@color %.2f %.2f %.2f %.2f\n", it.color[0], it.color[1], it.color[2], it.color[3]);
    put("--@maxStack %d\n", it.maxStack);
    put("--@type %d\n", it.type);
    put("--@durability %d\n", it.durability);
    put("--@modelType %d\n", it.modelType);
    put("--@useEffect %s\n", it.useEffect.c_str());
    put("--@handRot %.1f %.1f %.1f\n", it.handRot[0], it.handRot[1], it.handRot[2]);
    put("--@handOff %.2f %.2f %.2f\n", it.handOff[0], it.handOff[1], it.handOff[2]);
    put("--@handScale %.2f\n", it.handScale);
    put("--@handFov %.1f\n", it.handFov);
    put("--@handThickness %.2f\n", it.handThickness);
    put("--@handBumpMode %d\n", it.handBump);
    put("--@handShadingMode %d\n", it.handShading);
    if (!it.modelPath.empty()) put("--@model %s\n", it.modelPath.c_str());
    if (!it.srcPath.empty())   put("--@srcImg %s\n", it.srcPath.c_str());
    s += it.scriptTail;
    return s;
}

std::string formatBlock3D(const Block3DEntry& b3) {
    std::string s;
    char buf[512];
    auto put = [&](const char* fmt, auto... args) {
        snprintf(buf, sizeof(buf), fmt, args...);
        s += buf;
    };
    put("--@3dblock %s\n", b3.id.c_str());
    put("--@name %s\n", b3.name.c_str());
    put("--@desc %s\n", b3.desc.c_str());
    put("--@color %.2f %.2f %.2f %.2f\n", b3.color[0], b3.color[1], b3.color[2], b3.color[3]);
    put("--@modelType %d\n", b3.modelType);
    put("--@handRot %.1f %.1f %.1f\n", b3.handRot[0], b3.handRot[1], b3.handRot[2]);
    put("--@handOff %.2f %.2f %.2f\n", b3.handOff[0], b3.handOff[1], b3.handOff[2]);
    put("--@handScale %.2f\n", b3.handScale);
    put("--@handFov %.1f\n", b3.handFov);
    put("--@handThickness %.2f\n", b3.handThickness);
    put("--@handBumpMode %d\n", b3.handBump);
    put("--@handShadingMode %d\n", b3.handShading);
    if (!b3.modelPath.empty()) put("--@model %s\n", b3.modelPath.c_str());
    if (!b3.srcPath.empty())   put("--@srcImg %s\n", b3.srcPath.c_str());
    s += b3.scriptTail;
    return s;
}

std::string iconCandidate(const char* dir, const std::string& id) {
    const std::string rel = std::string(dir) + "/" + id + ".png";
    return fs()->exists(assetPath(rel.c_str())) ? rel : std::string();
}

} // namespace

// ---------------- 对外 ----------------

const std::vector<BlockEntry>& blocks() {
    if (!g_blocksLoaded) {
        refreshTexOverlays();   // 启用即生效：先把启用模组灌成贴图叠加层，再扫注册表
        scanBlocks(g_blocks);
        g_blocksLoaded = true;
        int withIcon = 0;
        for (const BlockEntry& b : g_blocks) if (!b.iconPath.empty()) withIcon++;
        UI_LOG_INFO("content blocks=%d withIcon=%d", (int)g_blocks.size(), withIcon);    }
    return g_blocks;
}

const std::vector<ItemEntry>& items() {
    if (!g_itemsLoaded) {
        scanItems(g_items);
        g_itemsLoaded = true;
        int withIcon = 0;
        for (const ItemEntry& it : g_items) if (!it.iconPath.empty()) withIcon++;
        UI_LOG_INFO("content items=%d withIcon=%d", (int)g_items.size(), withIcon);
    }
    return g_items;
}

const std::vector<Block3DEntry>& blocks3d() {
    if (!g_block3dsLoaded) {
        scanBlock3Ds(g_block3ds);
        g_block3dsLoaded = true;
        int withIcon = 0;
        for (const Block3DEntry& b : g_block3ds) if (!b.iconPath.empty()) withIcon++;
        UI_LOG_INFO("content 3dblocks=%d withIcon=%d", (int)g_block3ds.size(), withIcon);
    }
    return g_block3ds;
}

void invalidate() {
    g_blocksLoaded = false;
    g_itemsLoaded = false;
    g_block3dsLoaded = false;
    bumpContentRev();
}

// 内容改动版本号：落盘类 API 全部走这里（含模组作用域），世界侧据它决定要不要重建
static unsigned long long g_contentRev = 1;
unsigned long long contentRev() { return g_contentRev; }
void bumpContentRev() { g_contentRev++; }

// ---------------- 启用名单（唯一读点）----------------
// 一行一个模组目录名；界面写入走 modSetEnabledDir，写完调 refreshTexOverlays(true)。
// 只认「有 textures/blocks 的模组」为贴图叠加层：纯逻辑包不受影响。
static const char* kEnabledListFile = "userdata/mods/_enabled.txt";

const char* enabledListRel() { return kEnabledListFile; }

static std::vector<std::string> readEnabledLines() {
    std::vector<std::string> out;
    std::string text;
    if (!readFileUtf8(assetPath(kEnabledListFile).c_str(), text)) return out;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = trimCopy(text.substr(pos, eol - pos));
        if (!line.empty()) out.push_back(line);
        if (eol >= text.size()) break;
        pos = eol + 1;
    }
    return out;
}

std::vector<std::string> enabledModDirs() { return readEnabledLines(); }

// 名单缓存：contentRev 变了才重读盘。脚本在 tick 里查「我有没有被停用」，
// 不能每帧开文件；启停动作本身会 refreshTexOverlays(true) → bumpContentRev。
static unsigned long long g_enabledRev = ~0ull;
static std::vector<std::string> g_enabledCache;
static const std::vector<std::string>& enabledDirsCached() {
    const unsigned long long rev = contentRev();
    if (g_enabledRev != rev) {
        g_enabledCache = readEnabledLines();
        g_enabledRev = rev;
    }
    return g_enabledCache;
}

// mod.lua 里的 id（只看第一处 id = "..."），按目录缓存，同样跟 contentRev 走
static unsigned long long g_modIdRev = ~0ull;
static std::map<std::string, std::string> g_modIdCache;
static std::string modIdOfDir(const std::string& dir) {
    const unsigned long long rev = contentRev();
    if (g_modIdRev != rev) { g_modIdCache.clear(); g_modIdRev = rev; }
    auto it = g_modIdCache.find(dir);
    if (it != g_modIdCache.end()) return it->second;

    std::string id, text;
    if (readFileUtf8(assetPath(("userdata/mods/" + dir + "/mod.lua").c_str()).c_str(), text)) {
        size_t pos = 0;
        while (pos < text.size()) {
            size_t eol = text.find('\n', pos);
            if (eol == std::string::npos) eol = text.size();
            const std::string line = trimCopy(text.substr(pos, eol - pos));
            if (line.compare(0, 2, "id") == 0) {
                const size_t eq = line.find('=');
                if (eq != std::string::npos) {
                    const size_t q1 = line.find_first_of("\"'", eq);
                    if (q1 != std::string::npos) {
                        const size_t q2 = line.find(line[q1], q1 + 1);
                        if (q2 != std::string::npos) { id = line.substr(q1 + 1, q2 - q1 - 1); break; }
                    }
                }
            }
            if (eol >= text.size()) break;
            pos = eol + 1;
        }
    }
    g_modIdCache[dir] = id;
    return id;
}

std::string modDirOfId(const char* id) {
    if (!id || !*id) return std::string();
    for (const std::string& d : enabledDirsCached())
        if (modIdOfDir(d) == id) return d;
    return std::string();
}

bool modEnabledById(const char* id) { return !modDirOfId(id).empty(); }

bool modEnabledDir(const std::string& dir) {
    if (dir.empty()) return false;
    for (const std::string& d : enabledDirsCached()) if (d == dir) return true;
    return false;
}

// 启用名单的唯一写点：按目录名增删一行，写盘后让内容版本号 + 贴图叠加层跟上。
// 界面（模组页启停）与脚本都走这里，不再各写一份解析。
// 模组规则（2026-12-13）：mod.lua 里 `conflicts = { "别的 id", ... }` 声明互斥，
// 启用时由这里统一执行——把冲突方从名单里摘掉，方向和反向都认（谁后启用谁生效）。
// 启用名单的唯一写点：按目录名增删一行，写盘后让内容版本号 + 贴图叠加层跟上。
// 界面（模组页启停）与后续脚本入口都走这里，不再各写一份解析。
// 2026-12-13 路线定案：多光影模组允许同时启用、效果叠加，这里不做互斥停用。
bool setModEnabledDir(const std::string& dir, bool on) {
    if (dir.empty()) return false;
    std::vector<std::string> list = readEnabledLines();
    list.erase(std::remove(list.begin(), list.end(), dir), list.end());
    if (on) list.push_back(dir);
    std::string out;
    for (const std::string& d : list) out += d + "\n";
    const bool ok = writeFileUtf8(assetPath(kEnabledListFile).c_str(), out);
    refreshTexOverlays(true);
    return ok;
}

// 启用即生效（2026-12-10 用户口径「启用了为什么没效果」）：
// 把启用的、带 textures/blocks 的模组灌进 FaceTextures 的叠加层，再 +1 内容版本号，
// 世界那一帧比对到版本号就重建调色板 —— 启用/停用当场生效，不用重进世界。
// 只在「首次」和「启停变化」时跑（force），不做逐帧读盘。
void refreshTexOverlays(bool force) {
    static bool sApplied = false;
    if (sApplied && !force) return;

    std::vector<std::string> overlays;
    for (const std::string& d : readEnabledLines()) {
        const std::string rel = "userdata/mods/" + d;
        if (!fs()->exists(assetPath((rel + "/textures/blocks").c_str()))) continue;
        // 模组参数页的「方块贴图替换」关掉 = 不叠这一包的贴图（别的模组照常）
        if (!modEffectOn(d, "textures")) continue;
        overlays.push_back(rel);
    }
    setTexOverlays(overlays);
    sApplied = true;
    bumpContentRev();
}

// ---------------- 模组效果开关（2026-12-13）----------------
// mod.lua 的 effects 表 = 「这个模组有什么效果」的声明；effects.txt = 用户在模组参数页的开关。
// 这里只做「读声明 / 读开关 / 写开关」三件事，不含任何光影语义：某项关了要不要绕开由模组脚本自己判。
static const char* kEffectsFile = "effects.txt";

// 从一段 lua 文本里取 `key = "xxx"` 的字符串值（只认引号包住的值）
static std::string quotedValue(const std::string& s, const char* key) {
    const std::string pat(key);
    size_t pos = 0;
    while ((pos = s.find(pat, pos)) != std::string::npos) {
        if (pos > 0) {
            const char c = s[pos - 1];
            if (!(c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '{' || c == ',' || c == ';'))
            { pos += pat.size(); continue; }
        }
        size_t p = pos + pat.size();
        while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) p++;
        if (p >= s.size() || s[p] != '=') { pos += pat.size(); continue; }
        p++;
        while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) p++;
        if (p < s.size() && (s[p] == '"' || s[p] == '\'')) {
            const char q = s[p];
            const size_t e = s.find(q, p + 1);
            if (e != std::string::npos) return s.substr(p + 1, e - p - 1);
        }
        break;
    }
    return std::string();
}

// 取出 mod.lua 里 `effects = { ... }` 整段（大括号配对，跳过字符串与行注释）
static std::string effectsBlockOf(const std::string& text) {
    size_t pos = text.find("effects");
    while (pos != std::string::npos) {
        size_t p = pos + 7;
        while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) p++;
        if (p < text.size() && text[p] == '=') {
            p++;
            while (p < text.size() && (text[p] == ' ' || text[p] == '\t' || text[p] == '\n' || text[p] == '\r')) p++;
            if (p < text.size() && text[p] == '{') {
                int depth = 0;
                bool inStr = false;
                char q = 0;
                for (size_t i = p; i < text.size(); i++) {
                    const char c = text[i];
                    if (inStr) { if (c == q) inStr = false; continue; }
                    if (c == '"' || c == '\'') { inStr = true; q = c; continue; }
                    if (c == '-' && i + 1 < text.size() && text[i + 1] == '-') {
                        while (i < text.size() && text[i] != '\n') i++;
                        continue;
                    }
                    if (c == '{') depth++;
                    else if (c == '}') {
                        depth--;
                        if (depth == 0) return text.substr(p, i - p + 1);
                    }
                }
            }
        }
        pos = text.find("effects", pos + 7);
    }
    return std::string();
}

// effects.txt：一行一条 `效果id=0|1`
static std::map<std::string, bool> readEffectStates(const std::string& dir) {
    std::map<std::string, bool> out;
    std::string text;
    if (!readFileUtf8(assetPath(("userdata/mods/" + dir + "/" + kEffectsFile).c_str()).c_str(), text))
        return out;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = trimCopy(text.substr(pos, eol - pos));
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            const std::string k = trimCopy(line.substr(0, eq));
            const std::string v = trimCopy(line.substr(eq + 1));
            if (!k.empty()) out[k] = !(v == "0" || v == "false");
        }
        if (eol >= text.size()) break;
        pos = eol + 1;
    }
    return out;
}

// 声明缓存：跟 contentRev 走（改 mod.lua 或按开关都 +1）
static unsigned long long g_effectRev = ~0ull;
static std::map<std::string, std::vector<ModEffect>> g_effectCache;
std::vector<ModEffect> modEffectsOfDir(const std::string& dir) {
    if (dir.empty()) return {};
    const unsigned long long rev = contentRev();
    if (g_effectRev != rev) { g_effectCache.clear(); g_effectRev = rev; }
    auto it = g_effectCache.find(dir);
    if (it != g_effectCache.end()) return it->second;

    std::vector<ModEffect> out;
    std::string text;
    if (readFileUtf8(assetPath(("userdata/mods/" + dir + "/mod.lua").c_str()).c_str(), text)) {
        const std::string block = effectsBlockOf(text);
        const std::map<std::string, bool> states = readEffectStates(dir);
        // 顶层每个 {...} 是一条效果声明
        int depth = 0;
        size_t start = std::string::npos;
        bool inStr = false;
        char q = 0;
        for (size_t i = 0; i < block.size(); i++) {
            const char c = block[i];
            if (inStr) { if (c == q) inStr = false; continue; }
            if (c == '"' || c == '\'') { inStr = true; q = c; continue; }
            if (c == '{') {
                depth++;
                if (depth == 2) start = i;
            } else if (c == '}') {
                if (depth == 2 && start != std::string::npos) {
                    const std::string one = block.substr(start, i - start + 1);
                    ModEffect e;
                    e.id   = quotedValue(one, "id");
                    e.name = quotedValue(one, "name");
                    if (e.name.empty()) e.name = e.id;
                    if (!e.id.empty()) {
                        auto st = states.find(e.id);
                        e.on = (st == states.end()) ? true : st->second;
                        out.push_back(e);
                    }
                    start = std::string::npos;
                }
                depth--;
            }
        }
    }
    g_effectCache[dir] = out;
    return out;
}

bool modEffectOn(const std::string& dir, const std::string& effectId) {
    for (const ModEffect& e : modEffectsOfDir(dir))
        if (e.id == effectId) return e.on;
    return true;   // 没声明 = 不拦，效果照做
}

bool setModEffectDir(const std::string& dir, const std::string& effectId, bool on) {
    if (dir.empty() || effectId.empty()) return false;
    const std::vector<ModEffect> list = modEffectsOfDir(dir);
    if (list.empty()) return false;
    std::string out;
    bool touched = false;
    for (const ModEffect& e : list) {
        const bool v = (e.id == effectId) ? on : e.on;
        if (e.id == effectId) touched = true;
        out += e.id + (v ? "=1\n" : "=0\n");
    }
    if (!touched) return false;
    const bool ok = writeFileUtf8(assetPath(("userdata/mods/" + dir + "/" + kEffectsFile).c_str()).c_str(), out);
    bumpContentRev();            // 声明/开关缓存与界面行表都靠它刷新
    refreshTexOverlays(true);    // 贴图类效果开关要当场反映到世界（非贴图类等于空跑一次）
    return ok;
}

const BlockEntry* findBlock(const std::string& id) {
    for (const BlockEntry& b : blocks()) if (b.id == id) return &b;
    return nullptr;
}

// 子产物（流动块）的父块：脚本里 physLiquidSourceBlock 指的源液。
// 只认「源块」身份（physLiquidType==1），避免两个流动块互相指来指去绕圈。
const BlockEntry* liquidParentOf(const BlockEntry& b) {
    if (!isLiquidChild(b) || b.liquidSourceBlock.empty()) return nullptr;
    const BlockEntry* p = findBlock(b.liquidSourceBlock);
    return (p && p->liquidType == 1) ? p : nullptr;
}

const ItemEntry* findItem(const std::string& id) {
    for (const ItemEntry& it : items()) if (it.id == id) return &it;
    return nullptr;
}

const Block3DEntry* findBlock3D(const std::string& id) {
    for (const Block3DEntry& b : blocks3d()) if (b.id == id) return &b;
    return nullptr;
}

bool saveBlock(const BlockEntry& b) {
    if (b.id.empty()) return false;
    const std::string dir = g_scope.empty() ? std::string(kBlockDir) : (g_scope + "/blocks");
    fs()->ensureDir(assetPath(dir.c_str()));
    const std::string rel = dir + "/" + b.id + ".lua";
    const bool ok = writeFileUtf8(assetPath(rel.c_str()).c_str(), formatBlock(b));
    if (ok) { if (g_scope.empty()) invalidate(); else bumpContentRev(); }
    return ok;
}

bool saveItem(const ItemEntry& it) {
    if (it.id.empty()) return false;
    // 作用域为空 = 内核（老行为）；非空 = 模组包，写进 <scope>/items
    const std::string dir = g_scope.empty() ? std::string(kItemDir) : (g_scope + "/items");
    fs()->ensureDir(assetPath(dir.c_str()));
    const std::string rel = dir + "/" + it.id + ".lua";
    const bool ok = writeFileUtf8(assetPath(rel.c_str()).c_str(), formatItem(it));
    if (ok) { if (g_scope.empty()) invalidate(); else bumpContentRev(); }   // 模组包不在注册表里，不用重扫内核
    return ok;
}

bool saveBlock3D(const Block3DEntry& b3) {
    if (b3.id.empty()) return false;
    const std::string dir = g_scope.empty() ? std::string(kBlock3DDir) : (g_scope + "/3dblocks");
    fs()->ensureDir(assetPath(dir.c_str()));
    const std::string rel = dir + "/" + b3.id + ".lua";
    const bool ok = writeFileUtf8(assetPath(rel.c_str()).c_str(), formatBlock3D(b3));
    if (ok) { if (g_scope.empty()) invalidate(); else bumpContentRev(); }
    return ok;
}

bool removeBlock(const std::string& id) {
    if (id.empty()) return false;
    const std::string dir = g_scope.empty() ? std::string(kBlockDir) : (g_scope + "/blocks");
    const std::string rel = dir + "/" + id + ".lua";
    const std::string icon = iconCandidate(kBlockIconDir, id);
    fs()->removePath(assetPath(rel.c_str()));
    if (!icon.empty()) fs()->removePath(assetPath(icon.c_str()));
    if (g_scope.empty()) invalidate();            // 模组包不在注册表里，删了不必重扫内核
    else bumpContentRev();
    return true;
}

bool removeItem(const std::string& id) {
    const std::string dir = g_scope.empty() ? std::string(kItemDir) : (g_scope + "/items");
    const std::string rel = dir + "/" + id + ".lua";
    const std::string icon = iconCandidate(kItemIconDir, id);
    fs()->removePath(assetPath(rel.c_str()));
    if (!icon.empty()) fs()->removePath(assetPath(icon.c_str()));
    if (g_scope.empty()) invalidate();
    return true;
}

bool removeBlock3D(const std::string& id) {
    const std::string dir = g_scope.empty() ? std::string(kBlock3DDir) : (g_scope + "/3dblocks");
    const std::string rel = dir + "/" + id + ".lua";
    const std::string icon = iconCandidate(kBlock3DIconDir, id);
    fs()->removePath(assetPath(rel.c_str()));
    if (!icon.empty()) fs()->removePath(assetPath(icon.c_str()));
    if (g_scope.empty()) invalidate();
    return true;
}

BlockEntry makeDefaultBlock(const std::string& id, const std::string& name) {
    BlockEntry b;
    b.id = id;
    b.name = name;
    b.type = "固体组";
    b.scriptTail = defaultBlockTail();
    return b;
}

ItemEntry makeDefaultItem(const std::string& id, const std::string& name) {
    ItemEntry it;
    it.id = id;
    it.name = name;
    it.scriptTail = defaultItemTail();
    return it;
}

std::string blockIconPath(const BlockEntry& b) {
    return b.iconPath;   // 扫描时已解析（--@icon 优先，其次 engine/icons/blocks/<id>.png）
}

std::string itemIconPath(const ItemEntry& it) {
    return it.iconPath;
}

Block3DEntry makeDefaultBlock3D(const std::string& id, const std::string& name) {
    Block3DEntry b3;
    b3.id = id;
    b3.name = name;
    b3.scriptTail = defaultBlock3DTail();
    return b3;
}

std::string block3DIconPath(const Block3DEntry& b3) { return b3.iconPath; }

std::string nextBlockId() {
    // 2026-12-09 用户口径：方块内容全删过一轮，注册从 0 重来 —— 新号不再从 21 起，
    // 直接接着现有最大 block<N> 往后取（现在只有 block1/block2，下一个就是 block3）。
    int maxNum = 0;
    for (const BlockEntry& b : blocks()) {
        int n = 0;
        if (sscanf(b.id.c_str(), "block%d", &n) == 1 && n > maxNum) maxNum = n;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "block%d", maxNum + 1);
    return buf;
}

std::string nextItemId(int typeIdx) {
    // 与编辑页 7 类下拉同序：[工具][武器][发射器][弹药][材料][道具][食物]
    static const char* kPrefix[7] = {
        "tool", "weapon", "launcher", "ammo", "material", "item", "food"
    };
    int ti = (typeIdx >= 0 && typeIdx < 7) ? typeIdx : 0;
    const std::string prefix = std::string(kPrefix[ti]) + "_";
    int maxNum = 0;
    for (const ItemEntry& it : items()) {
        if (it.id.compare(0, prefix.size(), prefix) != 0) continue;
        int n = 0;
        if (sscanf(it.id.c_str() + prefix.size(), "%d", &n) == 1 && n > maxNum) maxNum = n;
    }
    return ui::fmt("%s%d", prefix.c_str(), maxNum + 1);
}

std::string nextBlock3DId() {
    int maxNum = 0;
    for (const Block3DEntry& b : blocks3d()) {
        int n = 0;
        if (sscanf(b.id.c_str(), "block3d%d", &n) == 1 && n > maxNum) maxNum = n;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "block3d%d", maxNum + 1);
    return buf;
}

// ---------------- 写入作用域（模组包） ----------------

void setWriteScope(const std::string& modRel) { g_scope = modRel; }
const std::string& writeScope() { return g_scope; }

bool loadItemFrom(const std::string& modRel, const std::string& id, ItemEntry& out) {
    if (modRel.empty() || id.empty()) return false;
    const std::string rel = modRel + "/items/" + id + ".lua";
    if (!parseItemFile(rel, id, out)) return false;
    // 图标跟着作用域走：包内 icons/items/<id>.png 优先，没有才回落内核
    // （以前只查 engine/icons/items —— 模组里新建的道具在列表里永远没图标）
    std::string ic = iconCandidate((modRel + "/icons/items").c_str(), out.id);
    if (ic.empty()) ic = iconCandidate(kItemIconDir, out.id);
    out.iconPath = ic;
    return true;
}

bool loadBlockFrom(const std::string& modRel, const std::string& id, BlockEntry& out) {
    if (modRel.empty() || id.empty()) return false;
    const std::string relPath = modRel + "/blocks/" + id + ".lua";
    Head h; std::string tail;
    if (!parseLua(relPath, h, tail)) return false;
    fillBlockFromHeads(h, tail, id, out);
    // --@icon 写的是相对资源根的全路径（内核 engine/icons/blocks、包内 <模组>/icons/blocks）
    if (!out.icon.empty() && fs()->exists(assetPath(out.icon.c_str()))) out.iconPath = out.icon;
    if (out.iconPath.empty()) out.iconPath = iconCandidate((modRel + "/icons/blocks").c_str(), out.id);
    if (out.iconPath.empty()) out.iconPath = iconCandidate(kBlockIconDir, out.id);
    return true;
}

bool loadBlock3DFrom(const std::string& modRel, const std::string& id, Block3DEntry& out) {
    if (modRel.empty() || id.empty()) return false;
    const std::string relPath = modRel + "/3dblocks/" + id + ".lua";
    Head h; std::string tail;
    if (!parseLua(relPath, h, tail)) return false;
    fillBlock3DFromHeads(h, tail, id, out);
    std::string ic = iconCandidate((modRel + "/icons/3dblocks").c_str(), out.id);
    if (ic.empty()) ic = iconCandidate(kBlock3DIconDir, out.id);
    out.iconPath = ic;
    return true;
}

// 模组包里的下一个可用 id：以内核的下一号为起点，跳过包内已占用
static std::string nextIdInDir(const std::string& dirRel, const char* prefix, int start) {
    std::vector<std::string> used;
    std::vector<plat::FsEntry> list;
    if (fs()->listDir(assetPath(dirRel.c_str()), list)) {
        for (const plat::FsEntry& e : list) {
            if (e.dir) continue;
            if (e.name.size() < 5 || e.name.compare(e.name.size() - 4, 4, ".lua") != 0) continue;
            used.push_back(stemOf(e.name));
        }
    }
    const std::string pfx = prefix;
    int n = (start > 0) ? start : 1;
    auto taken = [&](int v) {
        const std::string cand = ui::fmt("%s%d", pfx.c_str(), v);
        for (const std::string& u : used) if (u == cand) return true;
        return false;
    };
    while (taken(n)) n++;
    return ui::fmt("%s%d", pfx.c_str(), n);
}

std::string nextBlockIdIn(const std::string& modRel) {
    int start = 21;
    { // 内核下一号作为起点（解析 "blockN"）
        const std::string base = nextBlockId();
        int n = 0;
        if (sscanf(base.c_str(), "block%d", &n) == 1) start = n;
    }
    return nextIdInDir(modRel + "/blocks", "block", start);
}

std::string nextBlock3DIdIn(const std::string& modRel) {
    int start = 1;
    {
        const std::string base = nextBlock3DId();
        int n = 0;
        if (sscanf(base.c_str(), "block3d%d", &n) == 1) start = n;
    }
    return nextIdInDir(modRel + "/3dblocks", "block3d", start);
}

std::string nextItemIdIn(const std::string& modRel, int typeIdx) {
    static const char* kPrefix[7] = {
        "tool", "weapon", "launcher", "ammo", "material", "item", "food"
    };
    int ti = (typeIdx >= 0 && typeIdx < 7) ? typeIdx : 0;
    const std::string prefix = std::string(kPrefix[ti]) + "_";

    // 起点 = 内核的下一号，再往上加到包内也没被占用为止（与方块同一套 nextIdInDir）
    const std::string base = nextItemId(ti);
    int n = 0;
    if (sscanf(base.c_str() + prefix.size(), "%d", &n) != 1) n = 1;
    return nextIdInDir(modRel + "/items", prefix.c_str(), n);
}
} // namespace content
} // namespace ui


