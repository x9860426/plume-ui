# Plume-UI · UI 骨架规范

> 版本：v1（P0 立契约，2026-12-20 定稿）
> 地位：骨架爆改期间的**硬规则单源**。新代码与本规范冲突以本规范为准；与《必读/规范总纲》《系统派发清单》冲突时报维护者。
> 落点：`src/ui/screen/`（新骨架目录）；自检脚本 `tools/check_rules.ps1`；格式 `.clang-format`。
> 配套：《设计-骨架爆改计划.md》（设计总纲）、《检查方案-骨架爆改.md》（验收口径）、《系统派发清单.md》（已有派发点）。

---

## 1. 层级与命名

自下而上（= 渲染层序）：

```
AppWindow（OS 窗口，自绘窗口系统）
└─ 内容层 Screen（一页布局，可序列化）
   ├─ Area A（矩形视口 + 分割线拓扑）
   │  ├─ Strip（条带：header / toolbar / sidebar / statusbar / hud）
   │  └─ Space 实例（渲染内容：SpaceType + 私有 state）
   ├─ Area B ...
   └─ Screen 级浮层（菜单 / 对话框 / 下拉 —— 走现有 LayerStack）
自绘窗口层：悬浮窗 / 悬浮球（LayerStack，跨 Area、不裁剪）
   └─ 悬浮窗内容区同样是 Screen（可再 splitArea 分 Area）
HUD 层：toast / 悬浮文本
```

硬约定：

- Screen / Area / Strip / Space 用原名；5.3 的 Region 在本引擎叫 **Strip**（避开现有 `RegionSystem` 撞名）。
- 目录 `src/ui/screen/`；类型前缀 `Screen* / Area* / Strip* / Space*`；数据模型 `ScreenDef / AreaDef / StripDef / SpaceType`。
- **加新东西 = 加表行**：新页面 / 新区域类型 → 注册一条 `SpaceType` + 一行 `REGISTER_SPACE(...)`；禁止 `if (id == "...")` 分派。
- 已有系统能力唯一实现（滚动 / 裁剪 / 下拉 / 滑条 / 文本输入 / 按钮文字 / 图片 / 热键）一律走《系统派发清单》那一处，禁止第二套。
- 共享窗口：底的分支与悬浮窗（含悬浮窗内分割分支）地位对等；共享模式关 = 各宿主独立实例，开 = 同一 Space 实例绑多个宿主同步渲染（一份状态）。

## 2. 状态归属

| 状态种类 | 归属 | 禁止 |
|---|---|---|
| 窗口私有 | `win.getState<T>()` | namespace static / 全局变量 |
| Area 私有 | `Area` 实例字段 / `SpaceType::init` 返回的 state 指针 | 全局 map 按 id 存 |
| Screen 布局 | `ScreenDef`（序列化恢复） | 散落全局 bool / 坐标 |
| 跨窗共享服务 | 显式 service（单例白名单：全局热键 / 主题 / 设置 / 调度器） | 新增隐性单例 |
| 共享 Space 实例 | ScreenSystem 引用计数持有，宿主只是视口 | 各宿主各存一份状态副本 |

- **禁止新增** namespace static 可变状态、全局可变变量（旧有的进 P1 收编或白名单）。
- 跨帧只存 id / handle，不存窗口实例裸指针（用 `findWindow(id)`）。

## 3. 坐标与单位契约

- **逻辑像素（dp）**：布局、尺寸、字号、热区、圆角。Screen / Area / Strip / 分割线全部用 dp，统一乘 `g_uiCtx.scale` 一次。
- **屏幕像素**：`WindowInstance` 的 x/y/w/h、鼠标 / 触摸事件坐标、`RegionRequest` 的 x/y/w/h（相对窗口左上角，自己 ×scale）。
- 换算入口只此一处，禁止双重缩放（缩放 1.5 字变巨大 = 双重缩放）。
- 触屏热区 ≥ **24dp**（分割线、拖拽手柄同）；常量单源（如 `kTouchHitDp`），禁止散写数字。
- 字号：逻辑像素（控件库内部 ×scale），调用方不再乘。

## 4. 数据契约

- 结构体**只末尾追加字段**，同批改注释（违反 = 返工）。
- 序列化文件（`.layout` 等）必须带 `version` + `migrate*()`；读档先 migrate 再使用。
- 公共头分两档：`public`（对外契约）/ `internal`（引擎内部）；internal 禁止被业务 include。
- `SpaceType` 字段只末尾追加；已有回调签名不改名（要改同批迁移并记修改记录）。
- 开关 / 配置走表（配置表 / 注册表），不写隐式默认。

## 5. 文件粒度与行数上限

- 单个源文件 **≤ 1000 行**（`src/ui/**`；`third_party/`、纯生成数据表除外）。超限必须拆文件，或在白名单登记理由（`file-too-long|路径|理由`）。
- 同一函数里出现第二次同类逻辑 → 提成具名函数（授权内直接做）；单函数建议 ≤ 120 行。
- 禁止巨型共享私有头（`extern` 满天飞）；共享状态走 owner 的 `getState` 或显式 service。

## 6. 禁裸 new / delete

- Space 实例生命周期由 ScreenSystem（工厂 + 引用计数）管理；业务只登记 `SpaceType` 与调用挂载 API。
- `new` / `delete` 只允许出现在 `src/ui/screen/` 系统实现内部（工厂 / 回收）以及既有系统层。
- 业务需要对象 → 走 ScreenSystem / 窗口 state / 容器成员。

## 7. 输入规范（键鼠 / 触摸统一）

现状只有简单规范（KeyRouter 表序、唯一消费、滚动派发），本节补齐统一《输入规范》，P2 落地。

### 7.1 Pointer 抽象
- 鼠标 / 触摸 / 多指统一为一种指针事件：`PointerEvent { id（指针 id；鼠标=0，触摸=触点 id+1）, pos（屏幕绝对 = 窗口客户区绝对坐标，逻辑像素口径，与 Input::mouse() 同源）, button / 触点, phase（Down / Move / Up / Cancel / Enter / Leave）, mods, areaId（来源宿主 Area） }`；末尾追加 `scroll / pointerType / fingerCount / local（相对 Area.content 的局部坐标，系统填）/ host（0=底内容层，>0=悬浮窗实例 id）`。
- 触屏抬起发 `Up`；系统手势打断发 `Cancel`；鼠标与触摸触点各走独立 track（多指并发互不抢捕获）。
- **防双派发（硬规则）**：平台会把首触点折算成合成鼠标事件（MouseMove+MouseDown）。`screenUpdate` 入口在触摸触点表非空（`touchCount > 0`）时**跳过 id=0 的合成鼠标指针**，只派发真实触点（`id = touchId + 1`）——一次触摸只产生一个 Pointer id、一套 click / drag / release；已有 track 的 `pointerType` 随最新事件更新（不沿用旧类型）。
- 手势阈值按平台分支：长按阈值、双击间隔、拖拽启动阈值集中在输入系统一处（`ScreenTypes.h`：`kLongPressSec / kDoubleClickSec / kGestureSlopDp / kMergeCollapseRatio`）。

### 7.2 路由顺序（命中即唯一消费）
`自绘悬浮窗层（LayerStack 命中）→ Screen 级浮层 / 菜单 → 分割热区 / 拖线 → Area 的 Strip → Space 内容 → 全局热键`

### 7.3 捕获与成对
- 按下（Down）命中谁，后续 Move / Up 就送回谁：**drag + release 必须成对**，中途不移交、不丢 release。
- 手势打断 / 宿主销毁 → 输入系统补发 `Cancel` 清理捕获。
- hover 进入 / 离开成对（Enter / Leave）；触屏无 hover，PC 才映射。
- 点击手势：轻点 / 双击 / 长按；触屏热区 ≥ 24dp；拖线拖拽不误触滚动。

### 7.4 键盘与焦点
- 快捷键一律走 **KeyRouter** 注册表：`bind({key, mods, act, scope, contents, reason})`；按表序命中、命中即消费、无隐式全局兜底（`KSCOPE_ALL` 必须写 reason）；页面 / 处理器里禁止 `in.keyPressed(...)` 散写。
- 作用域优先级（由小到大）：文本输入焦点 → 当前页面（contents 限定）→ 窗口 → 全局（`KSCOPE_ALL`）。
- **文本输入有焦点时整条热键链让位**（字符流 / 光标 / Esc 归输入框，由 TextInputSystem 接管）。
- 键盘焦点链：Tab / Shift+Tab 遍历可聚焦控件，焦点可见；焦点窗销毁时清理焦点与捕获；Space / 处理器不自存焦点 bool（交给统一焦点管理器）。
- **落地状态（P3.1 已完成 2026-12-21；本段取代 P2 的 Area 级焦点环）**：统一焦点管理器 `ui::focus`（`src/ui/focus/FocusManager.*`）——
  - 可聚焦控件由 Space 声明：`SpaceType::collectFocus(Area&, void*, std::vector<FocusEntry>&)` 填 `FocusEntry{id,label,rect(屏幕绝对逻辑像素),enabled}`；激活 `SpaceType::focusActivate(Area&, void*, const char* id)`。**Space 不存焦点 bool、不自己画焦点环。**
  - 收集顺序：底主 Screen（host=0）各可见 Area 控件 → 各悬浮窗（Screen 型宿主由 provider 收集其 Area 控件：`registerHostFocus(win.id, collect, activate)`，如 `screen_float`；旧悬浮窗整窗一个节点，激活 = 置顶）→ 环回；焦点身份 `FocusRef{host, area, key}`，项消失自动清焦点，宿主关闭 `focus::forgetHost`。
  - 键绑定：Tab / Shift+Tab → `focus::stepActive(±1)`；Enter / Space → `focus::activateActive()`；**KSCOPE_ALL + reason**（文本输入有焦点时 KeyRouter 整链让位）。
  - 鼠标：ScreenArea 点击命中可聚焦控件 → `focus::focusAtPointer` 焦点跟随点击。
  - 焦点环：`focus::render(dev, scale)` 由 `AppWindow::frame` 在悬浮窗层之后、HUD（toast）之前调用（压所有宿主之上）；`screen::focusStep` 保留兼容，不再绑定键位。

### 7.5 共享窗口下的输入归属
- 同一 Space 实例挂多个宿主时：点击归命中的那个宿主 Area（`PointerEvent.areaId`）；键盘焦点按宿主 Area 记（同实例只有一份编辑状态）；规则变更写进本规范并记修改记录。
- **共享分支自动维护**：共享模式开时，`splitArea` 新建的同类型 Area（`screenNotifyAreaCreated`）自动接入同类型共享实例——底 Screen 新分支与其同类型 Area 共用实例；宿主（悬浮窗 / 悬浮窗内分割分支）新分支绑到主 Screen 同类型实例并登记为共享宿主（refs++）；`mergeArea` 移除分支（`screenNotifyAreaRemoved`）摘宿主登记，曾绑它的宿主改绑其它同类型 Area（无则保持独立实例）；主 Screen 关闭（`screenPrimaryGone`）宿主 `boundArea` 复位、引用随 `releaseAreaInstance` 递减。业务代码不直接调这三个函数。

## 8. 红线

1. 业务自管裁剪 / 滚动 / 下拉 / 文本输入 / 图片解码 / 热键散写 —— 走系统派发。
2. `if (id == "...")` 分派 —— 走注册表 / 配置表。
3. 新增 namespace static / 全局可变状态。
4. 结构体中间插字段 / 删字段不迁移。
5. 改 WindowManager / LayerStack / RegionSystem / 配置表结构加业务特判（确需扩展先单列理由）。
6. 裸 `new / delete` 出现在 `src/ui/screen/` 之外的新业务代码。
7. 未编译 / 带警告交付、未跑冒烟、未写修改记录、未写「未肉眼验收」；擅自 commit / push。
8. 用截图 / 界面自动化当验收证据。

## 9. 自检脚本

- 落点：`tools/check_rules.ps1`；白名单：`tools/check_rules_whitelist.txt`。
- 运行（PowerShell 7）：

```
pwsh -NoProfile -ExecutionPolicy Bypass -File F:\0-Plume-UI\Plume-UI+\tools\check_rules.ps1
pwsh -NoProfile -ExecutionPolicy Bypass -File F:\0-Plume-UI\Plume-UI+\tools\check_rules.ps1 -SelfTest
pwsh -NoProfile -ExecutionPolicy Bypass -File F:\0-Plume-UI\Plume-UI+\tools\check_rules.ps1 -Rule no-static-var
```

- 退出码：`0` = 违规清零（或在白名单内）；`1` = 存在未白名单违规；`2` = 脚本 / 白名单错误。
- 输出格式：每条 `相对路径:行: [规则ID] 原文`，末尾按规则汇总计数。

| 规则 ID | 抓什么（正则） | 范围 |
|---|---|---|
| `no-scissor` | `pushScissorRect\|pushScissor` | 业务（`src/ui/{win,page,screen,account}` 去系统文件） |
| `no-scroll-clamp` | `clamp(...scroll...)` | 同上 |
| `no-key-hook` | `keyPressed(` | 同上 |
| `no-raw-texture` | `createTexture(` / `stbi_load` | 同上 |
| `no-if-id` | `if (...id == "...")` | 同上 |
| `no-static-var` | `static ... =`（非 const / constexpr） | 同上 |
| `no-bare-new` | `new` / `delete` | `src/ui/screen/**` |
| `file-too-long` | 物理行数 > 1000 | `src/ui/**` |

- 白名单格式（一行一条，`|` 分隔，**理由必填**，缺理由脚本报错退出 2）：

```
# 规则ID|相对路径(支持 * 通配)|理由
no-static-var|src/ui/win/ModPage_Render.cpp|P1 收编前临时
```

- 跳过规则的系统文件（`src/ui/{win,page,account}` 下基础名）：RegionSystem / DropdownSystem / LayerStack / SplitterSystem / SliderSystem / TextInputSystem / TouchSystem / WindowButtons / WindowManager / WinControls* / SandboxSystem / LayerGraphSystem / ImageSystem / KeyRouter / HandlerRegistry / UiFonts / UiHotkeys / UiDialog / UiKernelApi / UiEngineContext / UiTime / StyleTpl / CtlParams / LuaWindowRegistry / ScrollContainerCanvas / SoloSandboxCanvas / UiContext / WinCommon / BusinessCtx / WIVecParams / EditCanvases / WinHandlers / WindowConfig / WindowInstance。
- 纯生成数据表（如着色器字符串表）超长需进白名单写理由。

## 10. 格式化

- 以项目根 `.clang-format` 为准（4 空格、K&R 括号同行、`PointerAlignment: Left`、`ColumnLimit: 0` 不强折长行、`SortIncludes: false`）。
- 只对新改 / 新增文件套用 `clang-format --style=file -i <file>`；禁止一次性全仓格式化（噪声大）。本机无 clang-format 时按同口径手写。

## 11. 交付与验收

- 每批改完：Release 零错误零警告（MinGW）→ 冒烟 `verify.ps1` 退出码 0（启动 4s alive / Responding、日志 `[E]=0`）→ 项目根 `修改记录\YYYY-MM-DD-HHMM-一句话.txt` → 写明「未肉眼验收」项 → 不 commit 不 push。
- Debug 默认不编，未编在交付里注明。
- 验收口径看《检查方案-骨架爆改.md》。