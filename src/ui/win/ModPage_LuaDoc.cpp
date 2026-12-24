// ModPage_LuaDoc.cpp：Lua 页面表（08 分片 §6 契约）→ 现有 WILayer 树。
//
// 定位：C++ 原语层负责「把一张页面表变成可画的东西」的加载器（08 §3）。
// 与 .mod 通路（ModPage_Doc.cpp）并列；这里只做纯数据解析，不绑世界 / ui 回调，
// 不开 io/os/debug 库。渲染、解算继续走现有 WILayer 通路，本文件不改绘制。
//
// 阶段 2 范围：四类家族（image / shape / text / control）的通用字段与专属字段；
// 控件种类键映射（4a）、参数 schema 与参数袋（4b）、事件名存储（5）已接。
#include "WinHandlers_ModPage.h"
#include "CtlParams.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace ui {
namespace modpage {

namespace {

// 页面表是纯数据：单独一个懒初始化 state，不进玩法脚本层（core/player）。
lua_State* docState() {
    static lua_State* L = nullptr;
    if (!L) {
        L = luaL_newstate();
        if (!L) return nullptr;
        luaL_requiref(L, LUA_GNAME, luaopen_base, 1);   lua_pop(L, 1);
        luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(L, 1);
        luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(L, 1);
        luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);  lua_pop(L, 1);
        luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);  lua_pop(L, 1);
    }
    return L;
}

std::string fStr(lua_State* L, int idx, const char* key, const std::string& def) {
    lua_getfield(L, idx, key);
    std::string v = def;
    if (lua_isstring(L, -1)) v = lua_tostring(L, -1);
    lua_pop(L, 1);
    return v;
}
float fNum(lua_State* L, int idx, const char* key, float def) {
    lua_getfield(L, idx, key);
    float v = def;
    if (lua_isnumber(L, -1)) v = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);
    return v;
}
int fInt(lua_State* L, int idx, const char* key, int def) {
    return (int)fNum(L, idx, key, (float)def);
}
bool fBool(lua_State* L, int idx, const char* key, bool def) {
    lua_getfield(L, idx, key);
    bool v = def;
    if (lua_isboolean(L, -1)) v = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return v;
}

// 数组第 i 个数字（1 起）
static float arrNum(lua_State* L, int idx, int i, float def) {
    lua_rawgeti(L, idx, i);
    float v = def;
    if (lua_isnumber(L, -1)) v = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);
    return v;
}

// type 字符串 → 现有 kind：0 图片 / 1 矢量 / 2 文本 / 3 交互控件
int kindOfType(const std::string& t) {
    if (t == "shape")    return 1;
    if (t == "text")     return 2;
    if (t == "control")  return 3;
    return 0;   // image / 未知 → 图片
}

// 矢量形状字符串 → shape 枚举：1 方形 2 圆 3 三角 4 多边形 5 菱形 6 五角星 7 箭头 8 胶囊（左右半圆 + 中间方形）
int shapeOf(const std::string& s) {
    if (s == "circle")   return 2;
    if (s == "triangle") return 3;
    if (s == "polygon")  return 4;
    if (s == "diamond")  return 5;
    if (s == "star")     return 6;
    if (s == "arrow")    return 7;
    if (s == "capsule")  return 8;
    return 1;
}

// 颜色参数串 → tint / tintRole（复用现有颜色串编解码，唯一口径）
void applyTint(const std::string& s, State::WILayer& L) {
    if (s.empty()) return;
    int token = 0;
    Color rgb;
    if (wctl::colorParamRead(&s, token, rgb)) {
        if (token > 0) { L.tintRole = token; L.tint = Color(1, 1, 1, 1); }
        else            { L.tintRole = 0;     L.tint = rgb; }
    }
}

// 文本色 / 描边色：现状存裸 Color；令牌色（t:）随主题表迁移到阶段 4，这里先忽略。
void readPlainColor(const std::string& s, Color& out) {
    if (s.empty()) return;
    int token = 0;
    Color rgb;
    if (wctl::colorParamRead(&s, token, rgb) && token == 0) out = rgb;
}

// kind 反向：0 image / 1 shape / 2 text / 3 control
const char* typeOfKind(int kind) {
    switch (kind) {
        case 1: return "shape";
        case 2: return "text";
        case 3: return "control";
        default: return "image";
    }
}

// shape 枚举反向：1 方形 2 圆 3 三角 4 多边形 5 菱形 6 五角星 7 箭头 8 胶囊
const char* shapeName(int shape) {
    switch (shape) {
        case 2: return "circle";
        case 3: return "triangle";
        case 4: return "polygon";
        case 5: return "diamond";
        case 6: return "star";
        case 7: return "arrow";
        case 8: return "capsule";
        default: return "square";
    }
}

// Lua 字符串字面量转义（中文原样 UTF-8；只转义控制符与引号反斜杠）
std::string luaEsc(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 2);
    for (char ch : s) {
        switch (ch) {
            case '\\': o += "\\\\"; break;
            case '"':  o += "\\\""; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:   o += ch;     break;
        }
    }
    return o;
}

std::string numStr(float v) {
    char b[32]; std::snprintf(b, sizeof b, "%.7g", (double)v);
    return b;
}

}  // namespace

bool loadPageLua(const std::string& path, std::vector<State::WILayer>& layers,
                 int& w, int& h, std::string& err, int* fit) {
    lua_State* L = docState();
    if (!L) { err = "Lua 状态初始化失败"; return false; }

    if (luaL_loadfile(L, path.c_str()) != LUA_OK) {
        err = lua_tostring(L, -1); lua_pop(L, 1); return false;
    }
    if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
        err = lua_tostring(L, -1); lua_pop(L, 1); return false;
    }
    if (!lua_istable(L, -1)) { err = "页面表不是 table"; lua_pop(L, 1); return false; }

    // 画布尺寸 size = {w, h}
    lua_getfield(L, -1, "size");
    if (lua_istable(L, -1)) {
        w = (int)arrNum(L, -1, 1, kWIEditArtW);
        h = (int)arrNum(L, -1, 2, kWIEditArtH);
    } else {
        w = (int)kWIEditArtW; h = (int)kWIEditArtH;
    }
    lua_pop(L, 1);
    // 页级布局适配：缺省 0 = 等比留白（老页面没有这个字段）
    if (fit) *fit = (fInt(L, -1, "fit", 0) == 1) ? 1 : 0;

    std::vector<std::string> parentNames;   // 与 layers 平行，第二遍按名字补 parentId

    lua_getfield(L, -1, "layers");
    if (!lua_istable(L, -1)) { err = "缺 layers 数组"; lua_pop(L, 2); return false; }

    const int n = luaL_len(L, -1);
    layers.clear();
    parentNames.reserve(n);

    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, -1, i);
        if (!lua_istable(L, -1)) { lua_pop(L, 1); continue; }

        State::WILayer Lr;
        Lr.name  = fStr(L, -1, "name", "");
        Lr.id    = fInt(L, -1, "id", i);
        const std::string type = fStr(L, -1, "type", "image");
        Lr.kind  = kindOfType(type);

        // rect = {x, y, w, h}，基准画板左上角起算；内部 dx/dy 相对画板中心（原点）。
        lua_getfield(L, -1, "rect");
        if (lua_istable(L, -1)) {
            const float rx = arrNum(L, -1, 1, 0.0f);
            const float ry = arrNum(L, -1, 2, 0.0f);
            Lr.w = arrNum(L, -1, 3, Lr.w);
            Lr.h = arrNum(L, -1, 4, Lr.h);
            Lr.dx = rx + Lr.w * 0.5f - kWIEditArtW * 0.5f;
            Lr.dy = ry + Lr.h * 0.5f - kWIEditArtH * 0.5f;
        }
        lua_pop(L, 1);

        Lr.anch    = fInt(L, -1, "anchor", Lr.anch);
        Lr.absDx   = fNum(L, -1, "absX", Lr.absDx);      // 绝对距离（px，不缩放）
        Lr.absDy   = fNum(L, -1, "absY", Lr.absDy);
        Lr.ang     = fNum(L, -1, "rotation", Lr.ang);
        Lr.rotPivot= fInt(L, -1, "pivot", Lr.rotPivot);
        Lr.opacity = fInt(L, -1, "opacity", Lr.opacity);
        Lr.visible = fBool(L, -1, "visible", Lr.visible);
        Lr.flipH   = fBool(L, -1, "flipH", Lr.flipH);
        Lr.flipV   = fBool(L, -1, "flipV", Lr.flipV);
        applyTint(fStr(L, -1, "tint", ""), Lr);

        // 家族专属字段
        if (Lr.kind == 1) {   // shape 矢量
            Lr.shape  = shapeOf(fStr(L, -1, "shape", "square"));
            Lr.vsides = fInt(L, -1, "sides", Lr.vsides);
            Lr.aa     = fBool(L, -1, "aa", Lr.aa);
            // 方形逐角圆润：`crn` 稀疏串（"i:v"）优先；只有旧键 round 时展开成四角同值
            {
                const std::string cs = fStr(L, -1, "crn", "");
                if (!cs.empty()) wi::cornerParse(cs, wi::kCornerRectCount, Lr.crn);
                float r = fNum(L, -1, "round", Lr.vround);
                Lr.vround = (r < 0.0f) ? wi::kRoundFollow : std::min(wi::kRoundMax, r);
                if (Lr.shape == 1 && cs.empty() && Lr.vround >= 0.0f)
                    for (int ci = 0; ci < wi::kCornerRectCount; ci++) Lr.crn[ci] = Lr.vround;
            }
            // 圆角随放大（默认关）+ 关闭时固化的半径（绝对长度，稀疏串 "i:v"）；缺字段 = 关 + 未固化
            Lr.vradFollow = fBool(L, -1, "radFollow", Lr.vradFollow);
    Lr.vmode = (int)fNum(L, -1, "vmode", (float)Lr.vmode);
    Lr.vstrokeOn = fBool(L, -1, "strokeOn", Lr.vstrokeOn);
    Lr.vstrokeWidthSys = fBool(L, -1, "strokeWidthSys", Lr.vstrokeWidthSys);
            {
                const std::string ps = fStr(L, -1, "radPx", "");
                if (!ps.empty()) wi::radParse(ps, wi::kCornerRectCount, Lr.vradPx);
            }
            wiVecRadiusFix(Lr);          // 旧档没有固化值：按读进来的尺寸补一次（之后放大不再变圆）
        } else if (Lr.kind == 0) {   // image 贴图
            Lr.path = fStr(L, -1, "src", Lr.path);
            Lr.aa   = fBool(L, -1, "aa", Lr.aa);
            Lr.blur = fBool(L, -1, "blur", Lr.blur);
        } else if (Lr.kind == 2) {   // text 文本
            Lr.text      = fStr(L, -1, "text", Lr.text);
            Lr.fontPath  = fStr(L, -1, "font", Lr.fontPath);
            Lr.fontSize = fNum(L, -1, "size", Lr.fontSize);
            Lr.lineGap   = fNum(L, -1, "lineGap", Lr.lineGap);
            Lr.charGap   = fNum(L, -1, "charGap", Lr.charGap);
            Lr.weight   = fInt(L, -1, "weight", Lr.weight);
            Lr.strokeW   = fNum(L, -1, "strokeW", Lr.strokeW);
            Lr.alignH    = fInt(L, -1, "alignH", Lr.alignH);
            Lr.alignV    = fInt(L, -1, "alignV", Lr.alignV);
            Lr.autoSize  = fInt(L, -1, "autoSize", Lr.autoSize);
            Lr.textType  = fInt(L, -1, "textType", Lr.textType);
            Lr.textShadow = fInt(L, -1, "textShadow", Lr.textShadow ? 1 : 0) != 0;
            Lr.shadowDist = fNum(L, -1, "shadowDist", Lr.shadowDist);
            Lr.shadowAng  = fNum(L, -1, "shadowAng", Lr.shadowAng);
            // 颜色串与颜色参数同一口径：t:<n> = 跟随主题令牌，c:... = 裸色（旧档只有裸值，按裸色读）
            auto readColorWithRole = [&](const char* key, Color& out, int& role) {
                int tok = 0;
                const std::string s = fStr(L, -1, key, "");
                if (s.empty()) return;
                Color rgb = out;
                if (wctl::colorParamRead(&s, tok, rgb)) {
                    out = rgb;
                    role = (tok > 0) ? tok : 0;
                } else {
                    readPlainColor(s, out);
                    role = 0;
                }
            };
            readColorWithRole("color", Lr.textColor, Lr.textRole);
            readColorWithRole("strokeColor", Lr.strokeColor, Lr.strokeRole);
            readColorWithRole("shadowColor", Lr.shadowColor, Lr.shadowRole);
        } else {   // control 交互控件：种类键 / 标签 / 事件名（事件名只存不派发）
            Lr.text    = fStr(L, -1, "label", Lr.text);
            Lr.onClick = fStr(L, -1, "onClick", Lr.onClick);
            const std::string ctl = fStr(L, -1, "ctl", "");
            if (!ctl.empty()) {
                const int ck = wctl::controlKindByKey(ctl);
                if (ck >= 0) Lr.tpl = ck;
            }

            // 参数袋 params = { 参数键 = 值 }：键 ↔ Pid 走桥接；bool = 0/1，数字进 nums，字符串进 strs
            //（颜色 / 字体 / 列表都用字符串写法，与颜色参数串编解码同一口径）。
            lua_getfield(L, -1, "params");
            if (lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2) != 0) {
                    const std::string pk = lua_isstring(L, -2) ? lua_tostring(L, -2) : "";
                    const int pid = wctl::paramPidByKey(pk);
                    if (pid > 0) {
                        if (lua_isboolean(L, -1))     Lr.ctlParams.setNum(pid, lua_toboolean(L, -1) ? 1.0f : 0.0f);
                        else if (lua_isnumber(L, -1)) Lr.ctlParams.setNum(pid, (float)lua_tonumber(L, -1));
                        else if (lua_isstring(L, -1)) Lr.ctlParams.setStr(pid, lua_tostring(L, -1));
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);

            // 旧字段快照同步：绘制侧以参数袋为准、旧字段兜底，读档后两边不许不一致。
            if (Lr.tpl >= 0) {
                const wctl::CtlDef& d = wctl::ctlDef(Lr.tpl);
                if (d.hasOn)  Lr.wOn  = Lr.ctlParams.num(wctl::P_ON,  Lr.wOn ? 1.0f : 0.0f) > 0.5f;
                if (d.hasVal) Lr.wVal = Lr.ctlParams.num(wctl::P_VAL, Lr.wVal);
                if (d.hasIdx) Lr.wIdx = std::max(0, (int)Lr.ctlParams.num(wctl::P_IDX, (float)Lr.wIdx));
            }
        }

        parentNames.push_back(fStr(L, -1, "parent", ""));
        // 新写法：直接写父级 id（唯一，不怕重名/空名）；老档没有就退回按名字解析
        Lr.parentId = fInt(L, -1, "parentId", -1);
        layers.push_back(std::move(Lr));
        lua_pop(L, 1);   // element table
    }
    lua_pop(L, 1);       // layers array
    lua_pop(L, 1);       // 顶层 table

    // 第二遍：老档（只有 parent 名字）按名字补 parentId（按名字定位，不按下标）；
    //   已经有 parentId 的（新档）不动 —— 重名 / 空名都不会再把父子关系弄丢
    std::map<std::string, int> byName;
    for (size_t i = 0; i < layers.size(); ++i) byName[layers[i].name] = layers[i].id;
    for (size_t i = 0; i < layers.size(); ++i) {
        if (layers[i].parentId >= 0) continue;
        if (!parentNames[i].empty()) {
            auto it = byName.find(parentNames[i]);
            layers[i].parentId = (it != byName.end()) ? it->second : -1;
        }
    }
    return true;
}

// ---------- 导出：WILayer 树 → Lua 页面表文本（与加载器字段对称） ----------
std::string pageLuaPath(const std::string& id) {
    return std::string(kPagesDir) + "/" + id + ".lua";
}

// 三级加载：mods/pages/ → userdata/mods/pages/ → assets/ui/pages/
bool loadPageWithFallback(const std::string& pageId, std::vector<State::WILayer>& layers,
                          int& w, int& h, std::string& err, int* fit) {
    // 1. 模组目录：mods/pages/<id>.lua
    const std::string modPath = std::string(kModPagesDir) + "/" + pageId + ".lua";
    if (loadPageLua(modPath, layers, w, h, err, fit)) return true;

    // 2. 玩家目录：userdata/mods/pages/<id>.lua
    const std::string firstErr = err;
    layers.clear();
    w = h = 0;
    if (loadPageLua(pageLuaPath(pageId), layers, w, h, err, fit)) return true;

    // 3. 项目示例：assets/ui/pages/<id>.lua
    const std::string secondErr = err;
    layers.clear();
    w = h = 0;
    const std::string assetPath = "assets/ui/pages/" + pageId + ".lua";
    if (loadPageLua(assetPath, layers, w, h, err, fit)) return true;

    err = firstErr + " / " + secondErr + " / " + err;
    return false;
}

std::string serializePageLua(const std::string& id, const std::string& name,
                             const std::vector<State::WILayer>& layers, int w, int h, int fit) {
    std::map<int, std::string> idName;
    for (const State::WILayer& L : layers) idName[L.id] = L.name;

    std::string o;
    o += "return {\n";
    o += "  id = \"" + luaEsc(id) + "\",\n";
    o += "  name = \"" + luaEsc(name) + "\",\n";
    o += "  version = 1,\n";
    o += "  size = { " + numStr((float)w) + ", " + numStr((float)h) + " },\n";
    // 页级布局适配（0 等比留白 / 1 贴边重排）：每个页面（= 一个悬浮窗）自己一份
    o += "  fit = " + std::to_string(fit == 1 ? 1 : 0) + ",\n";
    o += "  layers = {\n";

    for (const State::WILayer& L : layers) {
        // dx/dy 相对「设计画板中心」；反算左上角 rect 必须用 1920×1080 常量——
        // 加载器就是这么减的（rect → dx 也减 kWIEditArtW/H 的一半）。以前这里用页面存档 w/h，
        // 页面一存成 1920×1011、1920×1200，每存一次整页就往上飘 (1080-h)/2，越存越歪。
        const float rx = L.dx + kWIEditArtW * 0.5f - L.w * 0.5f;
        const float ry = L.dy + kWIEditArtH * 0.5f - L.h * 0.5f;
        o += "    {\n";
        o += "      name = \"" + luaEsc(L.name) + "\",\n";
        o += "      id = " + std::to_string(L.id) + ",\n";
        o += "      type = \"" + std::string(typeOfKind(L.kind)) + "\",\n";
        o += "      rect = { " + numStr(rx) + ", " + numStr(ry) + ", " + numStr(L.w) + ", " + numStr(L.h) + " },\n";
        o += "      anchor = " + std::to_string(L.anch) + ",\n";
        // 绝对距离（px，不缩放）：只在绑定非中心的那根轴生效；0 不写，省得满屏噪声
        if (L.absDx != 0.0f)          o += "      absX = " + numStr(L.absDx) + ",\n";
        if (L.absDy != 0.0f)          o += "      absY = " + numStr(L.absDy) + ",\n";
        if (L.ang != 0.0f)            o += "      rotation = " + numStr(L.ang) + ",\n";
        if (L.rotPivot != 4)           o += "      pivot = " + std::to_string(L.rotPivot) + ",\n";
        if (L.parentId >= 0) {
            // 父子写「id」（唯一、不怕重名/空名）；再带一份名字给手改 lua 的人看
            o += "      parentId = " + std::to_string(L.parentId) + ",\n";
            auto p = idName.find(L.parentId);
            if (p != idName.end()) o += "      parent = \"" + luaEsc(p->second) + "\",\n";
        }
        o += "      opacity = " + std::to_string(L.opacity) + ",\n";
        o += "      visible = " + std::string(L.visible ? "true" : "false") + ",\n";
        if (L.flipH) o += "      flipH = true,\n";
        if (L.flipV) o += "      flipV = true,\n";
        o += "      tint = \"" + luaEsc(wctl::colorParamWrite(L.tint, L.tintRole)) + "\",\n";

        if (L.kind == 0) {            // image
            if (!L.path.empty()) o += "      src = \"" + luaEsc(L.path) + "\",\n";
            o += "      aa = " + std::string(L.aa ? "true" : "false") + ",\n";
            o += "      blur = " + std::string(L.blur ? "true" : "false") + ",\n";
        } else if (L.kind == 1) {     // shape
            o += "      shape = \"" + std::string(shapeName(L.shape)) + "\",\n";
            o += "      sides = " + std::to_string(L.vsides) + ",\n";
            if (L.vround >= 0.0f) o += "      round = " + numStr(L.vround) + ",\n";
            if (L.shape == 1) {           // 方形：逐角值（只写有专属值的角，与 .mod 同一套编码）
                const std::string cs = wi::cornerText(L.crn, wi::kCornerRectCount);
                if (!cs.empty()) o += "      crn = \"" + luaEsc(cs) + "\",\n";
            }
            o += "      radFollow = " + std::string(L.vradFollow ? "true" : "false") + ",\n";
            if (L.vmode >= 0) o += "      vmode = " + std::to_string(L.vmode) + ",\n";
            if (L.vstrokeOn) o += "      strokeOn = true,\n";
            if (!L.vstrokeWidthSys) o += "      strokeWidthSys = false,\n";
            {
                // 固化半径（设计像素，绝对长度）：跟随时不写，等于「没固化」，下次关掉再按当时大小算
                const std::string ps = L.vradFollow ? std::string() : wi::radText(L.vradPx, wi::kCornerRectCount);
                if (!ps.empty()) o += "      radPx = \"" + luaEsc(ps) + "\",\n";
            }
            o += "      aa = " + std::string(L.aa ? "true" : "false") + ",\n";
        } else if (L.kind == 2) {     // text
            o += "      text = \"" + luaEsc(L.text) + "\",\n";
            if (!L.fontPath.empty()) o += "      font = \"" + luaEsc(L.fontPath) + "\",\n";
            o += "      size = " + numStr(L.fontSize) + ",\n";
            if (L.lineGap != 0.0f) o += "      lineGap = " + numStr(L.lineGap) + ",\n";
            if (L.charGap != 0.0f) o += "      charGap = " + numStr(L.charGap) + ",\n";
            o += "      weight = " + std::to_string(L.weight) + ",\n";
            if (L.strokeW != 0.0f) o += "      strokeW = " + numStr(L.strokeW) + ",\n";
            o += "      color = \"" + luaEsc(wctl::colorParamWrite(L.textColor, L.textRole)) + "\",\n";
            o += "      strokeColor = \"" + luaEsc(wctl::colorParamWrite(L.strokeColor, L.strokeRole)) + "\",\n";
            o += "      alignH = " + std::to_string(L.alignH) + ",\n";
            o += "      alignV = " + std::to_string(L.alignV) + ",\n";
            o += "      autoSize = " + std::to_string(L.autoSize) + ",\n";
            o += "      textType = " + std::to_string(L.textType) + ",\n";
            if (L.textShadow) {
                o += "      textShadow = 1,\n";
                o += "      shadowDist = " + numStr(L.shadowDist) + ",\n";
                o += "      shadowAng = " + numStr(L.shadowAng) + ",\n";
                o += "      shadowColor = \"" + luaEsc(wctl::colorParamWrite(L.shadowColor, L.shadowRole)) + "\",\n";
            }
        } else {                      // control：种类键 / 标签 / 事件名 / 参数袋
            if (!L.text.empty())    o += "      label = \"" + luaEsc(L.text) + "\",\n";
            if (L.tpl >= 0)          o += "      ctl = \"" + std::string(wctl::controlKeyByKind(L.tpl)) + "\",\n";
            if (!L.onClick.empty())  o += "      onClick = \"" + luaEsc(L.onClick) + "\",\n";

            // 参数袋：按行表顺序写「袋里真的设过」的键，保持文件干净、往返顺序稳定。
            const int prn = wctl::paramRowCount(L.tpl);
            const wctl::ParamRow* prs = wctl::paramRows(L.tpl);
            std::string ps;
            for (int i = 0; prs && i < prn; ++i) {
                const int pid = prs[i].id;
                const char* k = wctl::paramKeyByPid(pid);
                if (!k || !*k) continue;
                auto si = L.ctlParams.strs.find(pid);
                auto ni = L.ctlParams.nums.find(pid);
                if (si == L.ctlParams.strs.end() && ni == L.ctlParams.nums.end()) continue;
                if (!ps.empty()) ps += ", ";
                if (si != L.ctlParams.strs.end())
                    ps += std::string(k) + " = \"" + luaEsc(si->second) + "\"";
                else
                    ps += std::string(k) + " = " + numStr(ni->second);
            }
            if (!ps.empty()) o += "      params = { " + ps + " },\n";
        }
        o += "    },\n";
    }
    o += "  },\n";
    o += "}\n";
    return o;
}

}  // namespace modpage
}  // namespace ui
