// Screen 骨架 · 共享窗口（§3.8）：Space 实例引用计数 + 共享模式开关 + 多宿主绑定
//
// 语义：
//   · 共享模式关（默认）= 独立渲染：每个宿主 Area 一个 refs=1 的 Space 实例，各画各的、状态互不相干。
//   · 共享模式开 = 同步渲染：宿主登记（registerSharedHost，如悬浮窗 Area）与主 Screen 同类型 Area
//     共用同一个 SpaceInstance（refs++）；每帧每宿主各按自己 area.rect 裁剪后调同一个 render，
//     读同一份 state —— 一处改，所有宿主下一帧同步变。
//   · 引用计数：最后一个宿主关闭（或取消绑定）才调 SpaceType::shutdown；关掉一个宿主其余照常。
#include "Screen.h"
#include "../diag/ViolationSystem.h"
#include "../win/UiEngineContext.h"   // appEmbedded()：嵌入子窗（模拟底）的 Screen 不登记主屏
#include "../../core/Log.h"
#include <algorithm>
#include <cstring>

namespace ui {
namespace screen {
namespace {

struct SharedHost {
    Screen* scr = nullptr;
    AreaId  area = kAreaNone;
    AreaId  boundArea = kAreaNone;   // 绑定到主 Screen 的哪个 Area（kAreaNone = 未绑定/独立）
};

struct ScreenService {
    bool sharedMode = false;                 // 共享模式开关
    Screen* primary = nullptr;               // 主 Screen（底内容层；共享目标）
    std::vector<SharedHost> hosts;           // 共享宿主登记（悬浮窗等）
    std::vector<SpaceInstance*> sharedSpaces; // 共享标记 Space（SpaceType::shared=true）的唯一实例表（按 type 查；refs 归零即摘除）
    int nextInstId = 1;                      // SpaceInstance id 分配器
    int nextEmbedWinId = 900000;             // 内嵌窗口号分配器（Space 内嵌 WindowInstance 用；避开 LayerStack 实例 id）
    bool rendering = false;                  // screenRender 进行中（期间改布局 = 违规，见 screenSetRendering）
    // 分割线右键菜单目标（进程唯一 ctxmenu 窗一次只开一枚：打开时锁定 Screen + 分割线）
    Screen* menuScr = nullptr;
    int     menuSplit = -1;
    int     menuArea = -1;        // 外缘留白菜单命中的目标区域（-1 = 无）
};

// 显式 service 单例：共享模式开关 / 宿主登记表 / 实例 id（进程唯一；见《UI骨架规范》§2）
ScreenService& svc() {
    static ScreenService s;
    return s;
}

AreaId findAreaByType(const Screen& scr, const char* spaceType) {
    if (!spaceType || !spaceType[0]) return kAreaNone;
    for (const Area& a : scr.areas) {
        if (a.spaceType == spaceType) return a.id;
    }
    return kAreaNone;
}

const char* typeNameOf(const SpaceInstance* inst) {
    return (inst && inst->type && inst->type->id) ? inst->type->id : "?";
}

// 共享标记 Space（SpaceType::shared=true）：全进程同类型共用一个实例（一份状态）——
// 首个宿主建实例（refs=1），后续宿主导入同一实例（refs++）；最后释放者 refs 归零才摘表 + shutdown。
SpaceInstance* acquireSharedSpace(const SpaceType* type, Area& a) {
    ScreenService& s = svc();
    for (SpaceInstance* inst : s.sharedSpaces) {
        if (inst && inst->type == type) {
            inst->refs++;
            UI_LOG_INFO("[screen] shared space '%s': join instance %d refs=%d (area %d)",
                        typeNameOf(inst), inst->id, inst->refs, a.id);
            return inst;
        }
    }
    SpaceInstance* inst = new SpaceInstance();   // 实例工厂（§6 允许：screen 系统实现内部）
    inst->id = s.nextInstId++;
    inst->type = type;
    inst->refs = 1;
    inst->shared = true;
    if (type && type->init) inst->state = type->init(a);
    s.sharedSpaces.push_back(inst);
    UI_LOG_INFO("[screen] shared space '%s': new instance %d refs=1 (area %d)",
                typeNameOf(inst), inst->id, a.id);
    return inst;
}

// 共享实例释放：从共享实例表摘除（非共享实例不在表里，循环空跑）
void forgetSharedSpace(SpaceInstance* inst) {
    std::vector<SpaceInstance*>& v = svc().sharedSpaces;
    for (int i = (int)v.size() - 1; i >= 0; --i) {
        if (v[(size_t)i] == inst) { v.erase(v.begin() + i); return; }
    }
}

void bindHost(SharedHost& h) {
    ScreenService& s = svc();
    if (!s.sharedMode || !s.primary || !h.scr) return;
    Area* ha = findArea(*h.scr, h.area);
    if (!ha) return;
    h.boundArea = kAreaNone;
    const AreaId tid = findAreaByType(*s.primary, ha->spaceType.c_str());
    if (tid == kAreaNone) {
        if (ha->inst && ha->inst->refs <= 1) ha->inst->shared = false;   // 主 Screen 无同类型：保持独立实例
        return;
    }
    Area* ta = findArea(*s.primary, tid);
    if (!ta || ta == ha) return;
    bindShared(*ha, *ta);   // 已同实例时内部直接返回 false，不重复加引用
    if (ha->inst && ha->inst == ta->inst) {
        h.boundArea = tid;
        UI_LOG_INFO("[screen] shared host: host=%d area %d (%s) -> primary area %d, instance %d refs=%d",
                    h.scr->myHostId, ha->id, ha->spaceType.c_str(), tid,
                    ha->inst ? ha->inst->id : -1, ha->inst ? ha->inst->refs : 0);
    }
}

void unbindHost(SharedHost& h) {
    if (!h.scr) return;
    Area* ha = findArea(*h.scr, h.area);
    if (ha && h.boundArea != kAreaNone) {
        unshareArea(*ha);
        UI_LOG_INFO("[screen] shared host: area %d split to independent instance %d refs=%d",
                    ha->id, ha->inst ? ha->inst->id : -1, ha->inst ? ha->inst->refs : 0);
    }
    h.boundArea = kAreaNone;
}

// 宿主原绑定的主 Area 被移除：改绑主 Screen 其它同类型 Area（跳过 exclude 这个正被移除的 Area）
bool bindHostToOther(SharedHost& h, AreaId exclude) {
    ScreenService& s = svc();
    if (!s.sharedMode || !s.primary || !h.scr) return false;
    Area* ha = findArea(*h.scr, h.area);
    if (!ha) return false;
    Area* ta = nullptr;
    for (Area& a : s.primary->areas) {
        if (a.id == exclude) continue;
        if (a.spaceType == ha->spaceType && a.inst) { ta = &a; break; }
    }
    if (!ta) {
        if (ha->inst) ha->inst->shared = (ha->inst->refs > 1);
        return false;
    }
    bindShared(*ha, *ta);
    if (ha->inst && ha->inst == ta->inst) {
        h.boundArea = ta->id;
        UI_LOG_INFO("[screen] shared host: host=%d area %d (%s) rebound -> primary area %d, instance %d refs=%d",
                    h.scr->myHostId, ha->id, ha->spaceType.c_str(), ta->id,
                    ha->inst->id, ha->inst->refs);
        return true;
    }
    return false;
}

} // namespace

void initAreaSpace(Area& a) {
    a.space = findSpace(a.spaceType.c_str());   // 查注册表（无 if 分派）
    a.inst = nullptr;
    a.state = nullptr;
    if (!a.space) {
        if (a.spaceType.empty()) return;        // 空页（spaceType 留空）：不建 Space、不报违规
        // 运行期违规自检：填了未登记的 spaceType → 程序提醒（日志 + 屏幕红条 + F2 违规页）
        UI_VIOLATION("SCREEN_UNKNOWN_SPACE",
                     u8"Area(type=\"%s\") 用了未注册的 Space：先 SpaceRegistry.cpp registerBuiltinSpaces() 里 REGISTER_SPACE 再引用",
                     a.spaceType.c_str());
        return;
    }
    SpaceInstance* inst = nullptr;
    if (a.space->shared) {
        inst = acquireSharedSpace(a.space, a);  // 共享标记 Space：全进程同类型宿主共用一个实例（一份状态、处处同步）
    } else {
        inst = new SpaceInstance();  // 实例工厂（§6 允许：screen 系统实现内部）
        inst->id = svc().nextInstId++;
        inst->type = a.space;
        inst->refs = 1;
        if (a.space->init) inst->state = a.space->init(a);
    }
    a.inst = inst;
    a.state = inst->state;
}

SpaceInstance* areaInstance(Area& a) { return a.inst; }

void releaseAreaInstance(Area& a) {
    SpaceInstance* inst = a.inst;
    a.inst = nullptr;
    a.state = nullptr;
    if (!inst) return;
    inst->refs--;
    if (inst->refs > 0) {
        UI_LOG_INFO("[screen] space instance %d (%s) release: refs=%d keep (hosts remain)",
                    inst->id, typeNameOf(inst), inst->refs);
        return;
    }
    forgetSharedSpace(inst);   // 共享标记 Space：引用归零 → 从共享实例表摘除，下次再建新实例
    if (inst->type && inst->type->shutdown) inst->type->shutdown(a, inst->state);
    UI_LOG_INFO("[screen] space instance %d (%s) refs=0 shutdown", inst->id, typeNameOf(inst));
    delete inst;
}

bool bindShared(Area& host, Area& target) {
    if (!target.inst) return false;
    if (host.inst == target.inst) return false;
    releaseAreaInstance(host);          // 放下旧实例（旧实例 refs 归零则 shutdown）
    host.inst = target.inst;
    host.inst->refs++;
    host.inst->shared = true;
    host.space = target.space;
    host.spaceType = target.spaceType;
    host.state = host.inst->state;
    return true;
}

void unshareArea(Area& host) {
    if (!host.inst || host.inst->refs <= 1) return;
    SpaceInstance* old = host.inst;
    host.inst = nullptr;
    host.state = nullptr;
    old->refs--;                        // 其余宿主仍引用旧实例（不 shutdown）
    initAreaSpace(host);                // 新建独立实例（refs=1）
}

void registerSharedHost(Screen& hostScr, AreaId hostArea) {
    ScreenService& s = svc();
    for (SharedHost& h : s.hosts) {
        if (h.scr == &hostScr && h.area == hostArea) { bindHost(h); return; }
    }
    SharedHost h;
    h.scr = &hostScr;
    h.area = hostArea;
    s.hosts.push_back(h);
    bindHost(s.hosts.back());
}

void unregisterSharedHost(Screen& hostScr, AreaId hostArea) {
    ScreenService& s = svc();
    for (int i = 0; i < (int)s.hosts.size(); ++i) {
        if (s.hosts[(size_t)i].scr != &hostScr || s.hosts[(size_t)i].area != hostArea) continue;
        unbindHost(s.hosts[(size_t)i]);
        s.hosts.erase(s.hosts.begin() + i);
        return;
    }
}

void screenForgetSharedHost(Screen& scr) {
    ScreenService& s = svc();
    for (int i = (int)s.hosts.size() - 1; i >= 0; --i) {
        if (s.hosts[(size_t)i].scr == &scr) s.hosts.erase(s.hosts.begin() + i);
    }
}

// 渲染期改布局护栏（screenRender 进入/离开时置位；布局 API 检查到就报 [VIOLATION] 并拒绝修改）
void screenSetRendering(bool on) { svc().rendering = on; }
bool screenIsRendering() { return svc().rendering; }

void setPrimaryScreen(Screen* scr) {
    // 系统护栏：嵌入子窗（「模拟底」，AppWindow::createEmbedded）里的 Screen 不登记主屏——
    // 主屏（共享模式/诊断入口的目标）只归真窗口。调用方不用各自判断。
    if (appEmbedded()) return;
    ScreenService& s = svc();
    s.primary = scr;
    UI_LOG_INFO("[screen] primary screen -> %s (sharedMode=%d)",
                scr ? scr->def.id.c_str() : "(null)", s.sharedMode ? 1 : 0);
    if (!scr) {                                  // 解除主 Screen：宿主全部拆回独立实例（引用计数 -1，不留下悬空绑定）
        for (SharedHost& h : s.hosts) unbindHost(h);
        return;
    }
    if (s.sharedMode) {
        for (SharedHost& h : s.hosts) bindHost(h);
    }
}

// ---- 共享分支自动维护（splitArea / mergeArea / screenShutdown 内部调）----
// 共享模式开时：底 Screen 新拆出的同类型分支 → 与该类型已有 Area 共用同一实例（底分支同步渲染）；
// 宿主（悬浮窗 / 悬浮窗内分割分支）新拆出的 Area → 绑到主 Screen 同类型实例并登记为共享宿主（refs++）。
void screenNotifyAreaCreated(Screen& scr, AreaId id) {
    ScreenService& s = svc();
    if (!s.sharedMode || !s.primary) return;
    Area* na = findArea(scr, id);
    if (!na || !na->inst) return;
    if (&scr == s.primary) {
        Area* ta = nullptr;
        for (Area& a : s.primary->areas) {
            if (a.id != id && a.spaceType == na->spaceType && a.inst && a.inst != na->inst) { ta = &a; break; }
        }
        if (!ta) return;
        if (bindShared(*na, *ta)) {
            UI_LOG_INFO("[screen] shared branch: primary area %d (%s) -> area %d, instance %d refs=%d",
                        na->id, na->spaceType.c_str(), ta->id,
                        na->inst ? na->inst->id : -1, na->inst ? na->inst->refs : 0);
        }
        return;
    }
    const AreaId tid = findAreaByType(*s.primary, na->spaceType.c_str());
    Area* ta = (tid != kAreaNone) ? findArea(*s.primary, tid) : nullptr;
    if (!ta || !ta->inst) return;
    if (bindShared(*na, *ta)) {
        UI_LOG_INFO("[screen] shared branch: host=%d area %d (%s) -> primary area %d, instance %d refs=%d",
                    scr.myHostId, na->id, na->spaceType.c_str(), tid,
                    na->inst ? na->inst->id : -1, na->inst ? na->inst->refs : 0);
    }
    registerSharedHost(scr, id);   // 登记宿主（已同实例 → bindHost 只补 boundArea，不重复加引用）
}

void screenNotifyAreaRemoved(Screen& scr, AreaId id, const char* spaceType) {
    (void)spaceType;
    ScreenService& s = svc();
    // (a) 被移除的 Area 本身是宿主登记项：直接摘除（不 unshare，Area 即将销毁，引用由 releaseAreaInstance 递减）
    for (int i = (int)s.hosts.size() - 1; i >= 0; --i) {
        if (s.hosts[(size_t)i].scr == &scr && s.hosts[(size_t)i].area == id) s.hosts.erase(s.hosts.begin() + i);
    }
    // (b) 被移除的是主 Screen 的 Area：曾绑到它的宿主解绑，并改绑主 Screen 其它同类型 Area（没有则保持独立实例）
    if (&scr == s.primary) {
        for (SharedHost& h : s.hosts) {
            if (h.boundArea != id) continue;
            h.boundArea = kAreaNone;
            if (!bindHostToOther(h, id)) {
                UI_LOG_INFO("[screen] shared host: area %d target area %d removed -> stays independent", h.area, id);
            }
        }
    }
}

void screenPrimaryGone(Screen& scr) {
    ScreenService& s = svc();
    if (s.primary != &scr) return;
    for (SharedHost& h : s.hosts) h.boundArea = kAreaNone;   // 引用随 releaseAreaInstance 递减；下次 setPrimaryScreen 重绑
}

Screen* primaryScreen() { return svc().primary; }

// Space 内嵌 WindowInstance（如「调试」Space 复用调试设置窗 handler）用的内部窗口号：
// 从 900000 起递增，避开 LayerStack 的实例 id（区域滚动 / 沙盘等系统状态按 win.id 存）。
int screenAllocEmbedWinId() { return svc().nextEmbedWinId++; }

void setSharedMode(bool on) {
    ScreenService& s = svc();
    if (s.sharedMode == on) return;
    s.sharedMode = on;
    UI_LOG_INFO("[screen] sharedMode -> %d", on ? 1 : 0);
    for (SharedHost& h : s.hosts) {
        if (on) bindHost(h);
        else unbindHost(h);
    }
}

bool sharedMode() { return svc().sharedMode; }

// ---- 分割线右键菜单目标（ctxmenu 进程唯一一份项表，选中回调只回传 op → 目标存 service）----
void screenMenuSetTarget(Screen* scr, int splitId, int areaId) {
    ScreenService& s = svc();
    s.menuScr = scr;
    s.menuSplit = (scr && splitId >= 0) ? splitId : -1;
    s.menuArea = (scr && areaId >= 0) ? areaId : -1;
}

Screen* screenMenuTargetScreen() { return svc().menuScr; }
int     screenMenuTargetSplit() { return svc().menuSplit; }
int     screenMenuTargetArea() { return svc().menuArea; }

void screenShareLog(const Screen& scr, const char* tag) {
    UI_LOG_INFO("[screen] %s: host=%d areas=%d edges=%d verts=%d sharedMode=%d focus=%d hover=%d",
                tag ? tag : "share", scr.myHostId, (int)scr.areas.size(), (int)scr.edges.size(),
                (int)scr.verts.size(), sharedMode() ? 1 : 0, scr.focusArea, scr.hoverArea);
    for (const Area& a : scr.areas) {
        UI_LOG_INFO("[screen]   area %d '%s' type=%s instance=%d refs=%d shared=%d",
                    a.id, a.name.c_str(), a.spaceType.c_str(),
                    a.inst ? a.inst->id : -1, a.inst ? a.inst->refs : 0,
                    (a.inst && a.inst->shared) ? 1 : 0);
    }
}

bool focusStepActive(int delta) {
    Screen* p = svc().primary;
    if (!p) return false;
    return focusStep(*p, delta);
}

} // namespace screen
} // namespace ui