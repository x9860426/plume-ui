# Plume-UI · 骨架重构设计（爆改计划）

> 状态：**已完成 · P0、P1、P2、P3（P3.1~P3.8）、P4 全部交付（2026-12-21）**（检查方案：P0~P2 见 `检查方案-骨架爆改.md`，P3+P4 见 `检查方案-P3商业化补课.md`；硬规则见 `UI骨架规范.md`；旧页迁移见 `旧页迁移清单.md`；扩展规范见 `扩展指南.md`）
> 范围：首发 `F:\0-Plume-UI\Plume-UI+`；骨架成型后回灌 minixlu / Vastbox
> 参考：《参考-Blender5.3.md》（架构纪律对标）、`系统派发清单.md`、`01~14` 分片
> 硬前提：跨 **PC + Android**、触屏优先；**自绘窗口系统保留**（不走 OS 窗口）；内核不重写

---

## 1. 目标 / 非目标

**目标**
1. 给引擎补上「一页多渲染页」的头等骨架：`Screen → Area → Strip → Space`，带分割线（可拖比例 → 拖出拆分/合并/预览/单区最大化）。
2. 把「摸索出的规范」升级成「有图纸的规范」：数据契约、状态归属、坐标类型、命名/注释/格式化、版本迁移。
3. 商业化补课：IME 中文输入、键盘焦点链、undo/redo、多语言/字体回退、高 DPI/安全区、Android 生命周期、性能门限、自动化测试。
4. 共享窗口（共享模式开关）：渲染内容与宿主解耦——底和悬浮窗（含各自分割出的分支）地位对等；关共享 = 各自独立渲染，开共享 = 同一 Space 实例绑多个宿主同步渲染（一份状态，一处改处处同步）。
5. 输入规范补齐：键鼠/触摸从「简单规范」升级为统一《输入规范》——Pointer 抽象（鼠标/触摸/多指）、捕获与成对 drag+release、hover、手势阈值、键盘焦点链、快捷键作用域与优先级。
6. 全程不破坏现有业务：旧页面照常跑，新能力新骨架承载，逐页迁成 Space。

**非目标（明确不做）**
- 不抄 5.3 的 operator / RNA / bContext / DCC 操作符全家桶；不拷 GPL 代码。
- 不移植 5.3 的 OS 原生窗口模型（本引擎自绘窗口系统：`WindowConfig/WindowInstance/LayerStack/WindowManager/WindowButtons`，悬浮窗/悬浮球/模态窗都靠它，Android 同源）。
- 不重写内核：`RenderDevice`/GL/VK 后端、`wctl/pctl` 控件库、`Theme` 令牌、图片/字体/文本输入/`RegionSystem` 滚动裁剪/`KeyRouter`/`gset` 设置系统全部保留。
- 本轮不做：多 OS 窗口（PC 多开）、无障碍读屏。

---

## 2. 现状基线（2026-12-20）

**内核已有（保留，别重写）**：双后端渲染抽象、控件库、主题令牌、RegionSystem 滚动/裁剪、Dropdown/Slider/Splitter/TextInput、LayerStack 分层与悬浮窗层、KeyRouter、gset 设置/持久化、帧预算/区域降帧、F2 层级诊断、配置表驱动窗口/页面。

**差距（要修）**
| # | 问题 | 现状证据 |
|---|---|---|
| 1 | 无 Screen/Area/Space 层 | 一个 content handler 画整页；多视口靠业务自画 |
| 2 | 状态归属混乱 | `g_uiCtx` 全局 + `filemenu::g_*`、`modfile::g_*`、`filedoc::g_*` 等 namespace static；`WinHandlers_ModPage.h` 17 条 extern 被 9 个 cpp include |
| 3 | 巨型文件 | `ModPage_Interact` 1800+、`ControlDraw` 1800+、`WinHandlers_Graphics_Model` 800+ 行 |
| 4 | 坐标两套靠人记 | 逻辑像素 / 屏幕像素常混用，只写在文档里 |
| 5 | 数据契约没版本迁移 | 结构体只追加靠自觉；存档无版本号/迁移函数 |
| 6 | 平台补齐缺项 | 无 IME 中文输入、无键盘焦点链、无 undo/redo、无高 DPI 安全区统一口径 |
| 7 | 验证靠冒烟 | 无 UI 单测；规范靠文档+自觉 |
| 8 | 内容绑死整页，不能共享 | 一个 content handler 画整页；一份渲染内容不能同时挂到底的 Area、悬浮窗或悬浮窗内的分割分支 |
| 9 | 输入只有简单规范 | 有 KeyRouter 表序 / 唯一消费 / 滚动派发，但缺统一 Pointer 抽象、拖拽捕获成对约束、hover 进入离开、键盘焦点链、快捷键作用域与优先级 |

---

## 3. 目标架构

### 3.1 分层（自下而上 = 渲染层序）

```
AppWindow（OS 窗口）                     ← 对应 5.3 wmWindow
└─ content 层：Screen（页内布局，可序列化）
   ├─ Area A（矩形视口 + 分割线拓扑）
   │  ├─ Strip（条带：header / toolbar / sidebar / statusbar / hud）
   │  └─ Space 实例（挂在 Area 里的渲染内容，注册表驱动；可被多个宿主共享引用）
   ├─ Area B ...
   └─ Screen 级浮层（菜单 / 对话框 / 下拉 —— 沿现有自绘窗口 LayerStack）
自绘窗口层：悬浮窗 / 悬浮球（LayerStack，跨 Area、不裁剪）
   └─ 悬浮窗内容区 = 同样可以是 Screen（同套 Area/Strip/Space，可再分割）
       └─ Area → Space 实例（可与底上的 Area 指向同一份 Space 实例 = 共享窗口）
HUD 层：toast / 悬浮文本
```

**帧序（沿用现层表，只改内容层内部）**：`内容层(Screen，裁到顶栏下) → 顶栏 → 悬浮窗层 → HUD`。

**命名约定（避开现有 `RegionSystem` 撞名）**：5.3 的 Region → 本引擎叫 **Strip（条带）**；5.3 的 Screen/Area/Space 保留原名。目录建议 `src/ui/screen/`。

### 3.2 数据模型草案（只追加字段，带版本号）

```cpp
// Screen：一页布局（可存 userdata/.../*.layout）
struct ScreenDef {
    int version = 1;                  // 存档格式版本，读档走 migrateScreen()
    std::string id;
    std::vector<AreaDef> areas;
    std::vector<EdgeDef> edges;       // 分割线拓扑（阶段 2.2 用；2.1 先用 BSP 节点）
};
struct AreaDef {
    std::string id;
    Rect rect;                        // 由拓扑算出的矩形（逻辑像素）
    std::string spaceType;            // 当前 Space 类型 id（空 = 空页）
    std::vector<StripDef> strips;     // 条带：kind/align/size/visible
};
struct SpaceType {                    // 用注册表手动注册（同 WindowConfig/HandlerRegistry 风格）
    const char* id;                   // 如 "ui.page" / "view.3d" / "props" / "filetree"
    const char* name;
    void* (*init)(Area&);             // 返回私有状态，挂 Area 实例
    void (*shutdown)(Area&, void*);
    void (*render)(Area&, void*, RenderDevice*);
    bool (*click)(Area&, void*, const PointerEvent&);
    void (*hover)(Area&, void*, const PointerEvent&);
    bool (*wheel)(Area&, void*, const PointerEvent&);
    void (*drag)(Area&, void*, const PointerEvent&);
    void (*release)(Area&, void*, const PointerEvent&);
    void (*collectText)(Area&, void*, std::string&);
};
```

### 3.3 分割线：两步走
- **2.1（先能用）**：矩形网格/BSP 树，支持竖向/横向分割、拖分享比例、双击线收拢、单区最大化（`area->maximized`）。每个 Area 一个矩形，拖动线 = 重算两侧矩形。
- **2.2（5.3 同款）**：共享顶点/边拓扑（`ScrVert/ScrEdge` 思路：相邻 Area 共享边）；拖线拆分出新区、拖到边角合并、`screen_draw_split_preview` 式虚线预览、拖线自动对齐扩展。触屏优先：热区 ≥ 24dp、长按拖线、拆分手势带预览确认；PC 再映射 hover 增强。
- 尺寸/位置一律**逻辑像素（dp）**，统一乘 `g_uiCtx.scale`。

### 3.4 状态归属规则（新代码强约束）
| 状态种类 | 归属 |
|---|---|
| 窗口私有 | `win.getState<T>()` |
| Area 私有 | `Area` 实例字段 / `area.state`（Space::init 返回） |
| Screen 布局 | `ScreenDef`（序列化恢复） |
| 跨窗共享服务 | 显式 service（单例白名单：全局热键/主题/设置/调度器） |
| **禁止** | 新增 namespace static 可变状态、新增全局可变变量（现有逐步收编） |

### 3.5 输入路由与统一输入规范（现状只有简单规范 → P0 写进《UI骨架规范.md》输入章）
路由顺序：`自绘悬浮窗层(LayerStack 命中) → Screen 级浮层/菜单 → 分割热区/拖线 → Area 的 Strip → Space 内容 → 全局热键`
- **Pointer 抽象**：鼠标 / 触摸 / 多指统一成一种指针事件（id、位置、按键/触点、阶段），手势阈值按平台分支。
- **坐标契约**：事件位置 = 屏幕绝对像素；Area / Strip 内换算到自身逻辑坐标（dp），换算只此一处。
- **捕获**：按下命中谁，drag / release 就送回谁（成对 `drag + release`，中途不移交、不丢 release）；宿主销毁时清理捕获。
- **hover**：进入 / 离开成对触发；触屏无 hover，PC 才映射。
- **手势**：轻点 / 双击 / 长按；拖线等触屏热区 ≥ 24dp，拖拽不误触滚动。
- **键盘**：快捷键走 KeyRouter（表序命中、命中即消费、文本焦点让位）；键盘焦点链（Tab 遍历、焦点可见、焦点窗销毁清理）归统一焦点管理器管，Space 不自存焦点 bool。
- **共享窗口的输入归属**：同一 Space 实例挂在多个宿主时，点击归命中的那个宿主 Area；键盘焦点先按宿主 Area 记（同实例只有一份编辑状态），规则写进《输入规范》。
- 文本输入仍由 TextInputSystem 接管。

### 3.6 渲染与脏标记
- Screen 渲染：逐 Area 设 `setScissorRect(area.rect)` → 画 Strip → 调 `SpaceType::render` → 复位。
- 每 Area 独立 `dirty` 标记 + 独立重画；无变化 Area 复用上帧（接入现有帧预算/区域降帧）。
- 悬浮窗层/HUD 不裁剪、不属任何 Area（保持现有层序，已支持）。

### 3.7 数据契约
结构体只末尾追加字段 + 同批改注释（违反=返工）；序列化文件带 `version` + `migrate*()`；公共头分 `public/internal` 两档。

### 3.8 共享窗口（内容与宿主分离，共享模式开关）
- **宿主与内容分家**：Screen / Area 只是「宿主视口」；渲染内容 = Space 实例（`spaceType` + 私有 state）。底的分支（底 Screen 的 Area）和悬浮窗（内容区 = 一个 Screen，可再 `splitArea` 分分支）地位对等：两边都能分块、都能各挂各的内容，也都能挂同一份内容。
- **共享模式（开关）**：
  - 关（默认）= **独立渲染**：每个宿主 Area 挂自己的 Space 实例，各画各的、状态互不相干。
  - 开 = **同步渲染**：把同一 Space 实例绑到多个宿主（底的分支 / 悬浮窗 / 悬浮窗的分支），每帧每个宿主各按自己矩形视口裁剪并调用同一个 render、读同一份状态——一处改，所有宿主下一帧同步变。
  - 绑定与开关在运行时完成（如 `bindShared(spaceId, hostArea)` / 关掉共享即拆成各自实例）；布局只记「宿主 → spaceId + 是否共享」。
- **悬浮窗同套骨架**：悬浮窗内容区 = 一个 Screen（同样支持 Area / Strip / Space / 分割线 / 存盘），不再为悬浮窗另写整页 content handler；悬浮窗仍是 LayerStack 里的自绘窗口（跨 Area、不裁剪、不属任何 Area）。
- **生命周期**：共享实例由 ScreenSystem 引用计数持有，最后一个宿主关闭才 `shutdown`，关掉一个宿主不影响其他宿主；独立模式下一宿主一实例，随宿主关闭。
- **渲染**：`SpaceType::render(Area&, state, RenderDevice*)` 必须多宿主可重入——每个宿主 Area 先 `setScissorRect(area.rect)` 再调 render，渲染按传入 `area.rect` 取视口，禁止假设「整页只有一块视口」。
- **输入**：命中按宿主 Area 走；`PointerEvent` 带来源宿主（areaId），共享实例据此决定作用到哪份内容；键盘焦点归属见 §3.5。

---

## 4. 分阶段计划（每阶段一个 Gate，串行）

| 阶段 | 做什么 | 主要落点 | 退出条件（Gate） |
|---|---|---|---|
| **P0 立契约**（✅ 已完成 2026-12-20） | 写《UI骨架规范.md》：层级/命名/状态归属/坐标/数据契约/行数上限/禁裸 new-delete/**输入规范（Pointer 抽象、捕获、hover、手势、键盘焦点链、快捷键作用域与优先级）**；加 `.clang-format`、自检脚本（grep 违规形状：`pushScissor`、`keyPressed(`、`static.*=`、`if(id==`） | 文档 + 脚本 | 规范文档成文并挂索引；脚本能报违规清单 |
| **P1 拆雷**（✅ 已完成 2026-12-20） | ① 全局状态收编（`filemenu/modfile/filedoc/ModPage State` static → `win.getState`/实例）② 拆巨型文件（`ModPage_*` 去共享私有头、`ControlDraw`/`WinHandlers_Graphics_Model` 按职责拆）③ 坐标类型化（逻辑/屏幕像素区分）④ 输入调用点盘点（散写的键鼠判断/裸坐标换算列清单，能收编的收编进统一入口） | `ui/win/*` | 每批批后 Release 零警告 + 冒烟通过；`grep` 违规清零或登记白名单 |
| **P2 骨架**（✅ P2.1~P2.4 已完成 2026-12-21） | **2.1** Screen/Area/Strip/Space 注册表 + BSP 分割（拖比例）+ 布局序列化 + 内容层接入（一个 Demo Screen：左 3D 底视口 + 右属性条带）｜**2.2** 共享顶点/边拓扑 + 拆分/合并/预览线/单区最大化 + 触屏手势 ｜**2.3** 共享窗口：悬浮窗内容区接同一套 Screen/Area，Space 实例多宿主挂载（底 Area / 悬浮窗 / 悬浮窗内分割分支）+ 引用计数 + 统一输入路由（§3.5 规范落地）｜**2.4** 旧页面逐个包成 Space 类型迁移 | 新增 `src/ui/screen/*`；改 `AppWindow::frame` 内容层、悬浮窗内容区 | 见 §5 验收；旧页面零回归 |
| **P3 商业化补课**（✅ P3.1~P3.8 全部完成 2026-12-21） | **P3.1** 统一焦点管理器 ✅；**P3.2** IME 中文输入（+ `ime_test` 手工测试页）✅；**P3.3** tooltip 与光标形状（`ui/tip/TipSystem` → `Window::setCursorShape`）✅；**P3.4** undo/redo 命令栈（`ui/undo/UndoStack` + `ScreenUndo` + Ctrl+Z/Ctrl+Y，属性开关/视角复位/拖比例/拆分/合并/最大化）✅；**P3.5** 多语言与字体回退（`ui/i18n/I18n` 运行时切语言 + `Font` 回退链多纹理分段）✅；**P3.6** 高 DPI 与安全区（GetDpiForWindow + WM_DPICHANGED → `uiScaleEff` 单源 + safeArea inset）✅；**P3.7** Android 生命周期对齐（`EventKind::Lifecycle` + `AppWindow::handleLifecycle`）✅；**P3.8** 性能门限与超预算告警（`uiFrameBudgetMs` 单源 + 分项计时 + 节流告警 + F2 性能页 + overdraw 层叠）✅ | `ui/tip/`、`ui/undo/`、`ui/i18n/`、`ui/screen/ScreenUndo.*`、`Font`/`Element`、`platform/Window`、`Event.h`、`UiContext`、`AppWindow`、`Basic_Debug`、`UiMain --tiptest/--undotest/--i18ntest/--dpitest/--lifetest/--perftest` | 各批 Gate 见《检查方案-P3商业化补课.md》§2.6~§2.11（均已交付待复核） |
| **P4 工程化**（✅ 完成 2026-12-21） | API 分层(public/internal)、语义化版本、弃用流程；单元测试（控件/区域/布局/序列化）+ 自动冒烟；F2 诊断扩到帧时/overdraw；扩展指南 + 「新增 Space 四步」模板 | `tests/ui_core_test.cpp`（`ui_core_test.exe` 36 项）、`扩展指南.md`（平台+项目根）、`引擎版本.md`；F2 性能页分项/层叠 | ✅ 单测 36/36 PASS + clean 重编零告警 + `verify.ps1` 核心 6 PASS + `check_rules` 0 违规（§2.12） |

---

## 5. 验收标准（P2 完成时）
- Demo Screen 两 Area（左 3D 视口 / 右属性）可拖分割线、重启读回布局、布局文件带版本可迁移。
- 悬浮窗跨 Area 显示不被裁剪、不被顶栏压、可点击（现有能力回归）。
- 新增一个 Space 类型 = 注册表加一条 + 新建 1 个文件，不改引擎核心（无 `if(id=="...")`）。
- 拆分/合并/单区最大化可用；触屏热区 ≥ 24dp 可拖。
- 共享窗口：底和悬浮窗都能分割出分支；共享模式关 = 各宿主独立渲染互不影响；共享模式开 = 同一 Space 实例同时渲染到底 Area 与悬浮窗（或悬浮窗内分割分支），一处改两边同步；关掉其中一个宿主另一个照常显示与交互。
- 输入规范落地：鼠标/触摸走统一 Pointer 路由；拖线 drag+release 成对；快捷键走 KeyRouter；焦点窗销毁后捕获与焦点清理干净。
- Release 零错误零警告；`grep` 违规形状清零；修改记录/文档同步。

---

## 6. 风险与回退
- 状态收编影响面大 → 一次只收一个窗口模块 + 编译 + 冒烟，单独记录可回退。
- 分割拓扑复杂 → 先 BSP（2.1）后拓扑（2.2），2.1 先验收再上 2.2。
- 触屏/PC 双输入 → Pointer 抽象先行，手势阈值按平台分支。
- 共享窗口多宿主复杂度（同帧多视口、引用计数、输入/焦点归属）→ 先做「同一实例多宿主只读显示」，再加交互；生命周期与焦点归属规则先写进《输入规范》再写代码。
- 旧页迁移风险 → 旧 handler 与新 Space 并存，不一次性全迁。
- 每阶段独立可回退（修改记录 + 备份）。

---

## 7. 参考与速查
- `参考-Blender5.3.md`（§2 该学 / §3 不该学 / §6 跨平台前提 / §7 窗口模型差异）
- `系统派发清单.md`（派发点/禁止项/自检）；`01~14` 分片；`想法.md`（需求池）
---

## 8. 小白话：以后怎么调用（写给用引擎的人 / AI）

> 一句话总原则：**你只"填表 + 写画什么"，不写"怎么裁、怎么挡、怎么命中、怎么存"。** 系统派发 = 表里有登记 → 你填请求结构体 → 调系统函数 → 系统只有一份实现。

### 8.1 先记住 3 句
1. **加新东西 = 加表行**：新页面类型→注册一条 `SpaceType`；新窗口→`WINDOW_CONFIGS[]` 加一条；新热键→`buildKeyBindings()` 加一行。禁止 `if (id == "xxx")`。
2. **画之前先问"系统有没有"**：滚动/裁剪找 `g_regions`、下拉找 `g_dropdowns`、滑条 `g_sliders`、文字输入 `g_winMgr.textInput()`、按钮/文字 `wctl::`、图片 `g_images`、颜色 `currentColors()`。有就 3 行调用，没有才新建并登记。
3. **状态挂对象上**：窗口私有放 `win.getState<T>()`、Area/Space 私有放实例里；**不许再写 `static` 全局**那样一关窗还赖着。

### 8.2 对照表：想干啥 → 调啥
| 我想干的事 | 你写什么（小白话） | 谁替你干 |
|---|---|---|
| 做一个新页面/编辑器 | 写 6~9 个小函数（初始化、画、点、悬停、滚轮、拖、松、收文本）+ 注册一行 | 引擎负责切页、布局、裁剪、重画、输入分发 |
| 页面里分左右两块 | `splitArea(scr, 区域A, 竖切, 0.3f, "props")` | 生成两块矩形 + 中间分割线（能拖、能存盘） |
| 让用户拖分割线 | 不用写！ | ScreenSystem 管拖线/预览/拆分/合并 |
| 代码里改比例 | `setSplitRatio(scr, 分割线id, 0.4f)` | 重算两侧矩形 |
| 单区最大化 | `maximizeArea(scr, 区域id)` / 再调一次还原 | 存还原矩形 |
| 弹一个窗口（设置/菜单/确认框） | `openWindow("settings")` / `pendingOpen("file_confirm")` | LayerStack 管层级、关闭、焦点；悬浮窗自动在 Screen 之上 |
| 同一份内容显示在底和悬浮窗（同步渲染） | 开共享模式：`bindShared(spaceId, 宿主Area)`（底分支 / 悬浮窗 / 悬浮窗分支都行）；关共享 = 各自独立 | ScreenSystem 管引用计数、裁剪、多视口同步渲染；输入按宿主分发 |
| 窗口里滚动列表 | `g_regions.begin(dev, win, {x,y,w,h,tab,id})` → 画 → `g_regions.end(dev,h,总高)` | 裁剪、滚轮、滚动条、拖动、越界 clamp |
| 下拉框 | 填好 `DropdownRequest`（按钮矩形、选项、选中项、id）调 `g_dropdowns` | 三态、展开收起、翻转、吞点击 |
| 输入文字 | `g_winMgr.textInput().requestFocus(...)` + `EditText` + `drawInput` | 焦点、光标、退格、回车、UTF-8 |
| 按钮/文字 | `wctl::drawBtn(...)` / `wctl::drawTextScaled(...)` | 主题色、字号换算、圆角规则 |
| 显示图片 | `g_images.load(dev, 路径, 最大像素)` + `g_images.draw(...)` | 解码、缓存、抗锯齿、按设备释放 |
| 加一个快捷键 | `buildKeyBindings()` 里 `bind({key, mods, 动作, 范围, 内容页, 理由})` | 文本焦点让位、按表序命中、命中即消费 |
| 全局提示 | `ui::showToast(u8"已保存")` / `ui::floatText(...)` | 层序（压所有浮窗）、倒计时、动画 |
| 读/存一个设置项 | 设置行表加 `Row`（`key = "xxx.yyy"`） | `ui_settings.txt` 自动读写、静默 0.5s 落盘 |

### 8.3 完整例子：做一个"左边 3D 视口、右边属性栏"的页面（3 步）
```cpp
// 第 1 步：写一个 Space 类型（就是"这个区域里画什么/点什么"）
namespace {
struct MyView3dState { float yaw = 0, pitch = 0; };   // 私有状态放这里，别写 static
void* s3dInit(ui::Area& a)      { return new MyView3dState(); }
void  s3dShutdown(ui::Area& a, void* s) { delete (MyView3dState*)s; }
void  s3dRender(ui::Area& a, void* s, RenderDevice* dev) {
    ui::drawRect(dev, a.rect, Color(0.24f,0.24f,0.24f,1));   // 区域裁剪系统已设好，不用 setScissorRect
    // ……画立方体/网格：用 a.rect 当视口矩形
}
bool  s3dClick(ui::Area& a, void* s, const ui::PointerEvent& p) { return a.rect.contains(p.pos); }
void  s3dHover(ui::Area& a, void* s, const ui::PointerEvent& p) {}
bool  s3dWheel(ui::Area& a, void* s, const ui::PointerEvent& p) { return false; }
void  s3dDrag(ui::Area& a, void* s, const ui::PointerEvent& p) {}
void  s3dRelease(ui::Area& a, void* s, const ui::PointerEvent& p) {}
void  s3dCollect(ui::Area& a, void* s, std::string& t) {}
const ui::SpaceType kSpaceView3d = { "view.3d", u8"3D 视口", s3dInit, s3dShutdown, s3dRender,
    s3dClick, s3dHover, s3dWheel, s3dDrag, s3dRelease, s3dCollect };
} // namespace

// 第 2 步：注册一行（放在启动时的 registerAllSpaces() 里）
REGISTER_SPACE(kSpaceView3d);           // props 同理：REGISTER_SPACE(kSpaceProps);

// 第 3 步：写布局（代码或 .layout 文件都行）
ui::ScreenDef scr; scr.id = "my_work";
ui::AreaId a = ui::addArea(scr, 0, 0, 1280, 720, "view.3d");          // 整页先给 3D 视口
ui::AreaId b = ui::splitArea(scr, a, ui::DIR_VERTICAL, 0.72f, "props"); // 竖切：72% 给 3D，右边 28% 给属性
```
跑起来之后：中间那条线用户能拖（触屏也行）、拖了会重算两边矩形、布局能存盘；悬浮窗照样能压在页面上、不被这条线和 Area 裁剪；你一行 scissor/命中/滚轮都没写。

### 8.4 新旧写法对照（同一件事）
| 以前（现在） | 以后（新骨架） |
|---|---|
| 写 `WinHandler` 一整套 + `WindowConfig` 挂一整页 | 写 `SpaceType` 注册一行；一个页面类型=一个 Space |
| 一页里想分块：业务自己算 x=0..W*0.3 再手动收点击 | `splitArea(...)` 得到两块，系统管矩形/拖线/存盘 |
| 手动 `setScissorRect` / 自画分割线 | 系统按 `area.rect` 裁剪；`SplitterSystem`/ScreenSystem 画线 |
| 全局 `g_xxx` 记住这次打开哪个页 | 布局在 `ScreenDef` 里存盘，Area 的状态在 `area.state` |
| 切换内容 = 换整个 content handler | 同一个 Screen 里换某个 Area 的 `spaceType` 就行 |
| 悬浮窗里想再分块：另写一套 content handler | 悬浮窗内容区也是 Screen，`splitArea(...)` 同套写法 |

### 8.5 如果我想"调用系统派发"，口诀
1. 查《系统派发清单》有没有 → 有就只填它的 `Request` 结构（坐标、id、内容总高/选项/回调…）；
2. 调它的 `draw/begin/handlePress` 等入口（一般 1~3 行）；
3. 它返回的句柄/是否消费 才拿来用（`h.clipX / h.scrollY`、`if (g_sliders.handlePress(win,m)) return true;`）；
4. **不复制**系统内部算法（不写 clamp、不写滚动条宽度、不写窗口 id 判断）；缺能力就让系统加参数，不在业务里绕。