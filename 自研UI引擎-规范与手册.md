# 自研UI引擎：规范 + 使用手册（合并版 2026-11-11）

> 合并自：自研UI引擎规范 / 热键系统规范 / 图片抗锯齿规范 / 引擎使用手册-AI必读。
> 代码位置：`E:\0-workspace\0-UI engineering\Plume-UI\src`（原 UI引擎- 已改名）。
> 冲突时以 `1-规范整理/全项目类型/` 通用规范 + 本文件为准。
> AI 接手顺序：重读本文件 + `想法.md` → 重扫 `src/` 现状 → 想法先落盘 → 复述目标 → 动手 → 双编译零警告 → 写记忆 md。

---

## 0. 接手流程（顺序不可调）

1. 重读 `1-规范整理` 全部规范 + 本手册 + 项目根 `想法.md`
2. 重新扫描 `src/` 目录现状（禁止拿对话记忆当现状）
3. 用户有新想法 → 先写进 `想法.md` 再写代码
4. 开工前向用户复述"我理解到的当前目标"，确认后动手
5. 完成后：双编译（Release + Debug）零错误零警告 → 写记忆 md → 更新想法状态

---

## 1. 全局心智模型（先建立这个，再写任何代码）

### 1.1 三类模块，职责严格分离

| 模块 | 职责 | 你写的代码属于哪类 |
|------|------|------------------|
| **计算模块**（业务/扩展） | 写"画什么、怎么交互" | `WinHandlers_*.cpp`、`Pages_*.cpp`、`AppContentHandler` |
| **规范模块**（系统派发） | 通用行为唯一实现 | `RegionSystem` / `WindowManager` / `LayerStack` / `DropdownSystem` / `TextInputSystem` / `KeyRouter` / `WindowButtons` / `ImageSystem` / 配置表 |
| **渲染模块**（底层抽象） | 屏蔽 GL/VK 差异 | 一般不碰；新增绘制能力 = `RenderDevice` 接口 + GL/VK 各实现 + wctl 包装 |

**判定**：同一段通用逻辑（滚动/裁剪/按钮/下拉/命中/计时/定位）出现第 2 处 = 收编信号，改系统而不是复制。

### 1.2 派发形状（一切通用行为的统一形状）

```
扩展代码声明意图（申请/注册/填请求结构体）
        ↓
系统唯一实现（统计/打包/裁剪/滚动/画滚动条/写值）
        ↓
系统返回打包结果（Handle / 写好的 target / 自动生成的容器）
```

### 1.3 单位契约（违反 = 缩放后全部错位，最高频错误）

| 量 | 单位 | 说明 |
|----|------|------|
| `g_uiCtx.scale` | 倍率 | 逻辑像素 → 屏幕像素的唯一换算因子（= 逻辑高/600 × uiScaleUser，下限 0.5） |
| `g_uiCtx.winW / winH` | 屏幕像素 | 当前视口（画布）尺寸 |
| `WindowConfig::defaultW/H、minW/H、titleBarH、cornerRadii…` | **逻辑像素** | 建窗时系统自动 × scale 换算，业务不用管 |
| `WindowInstance::x/y/w/h` | **屏幕像素** | 绘制与命中共用；逻辑尺寸 = `win.x + 逻辑值 * scale` |
| `RegionRequest / RegionHandle / DropdownRequest::btnRect / 鼠标坐标` | **屏幕绝对坐标** | 系统不做 scale 换算；要 100 逻辑像素就是 `100.0f * g_uiCtx.scale` |
| 字号参数（drawTextScaled 的 px、drawInput 的 px） | **逻辑像素** | 内部自己乘 scale；从屏幕像素高换算字号用 `wctl::textPxForCtrl(ctrlScreenH)`，**禁止再乘 scale** |

> 历史教训：把逻辑像素直接塞进屏幕坐标参数（或反之）→ 缩放≠1 时整体偏移/字号翻倍。
> 判断单位的最快方法：把 UI 缩放调到 1.5，若字号明显巨大 = 双重缩放 bug。

### 1.4 全局入口（AppFwd 宏，"当前应用"而非"全局"）

多应用架构：每个 `AppWindow` 独立持有整套栈。以下宏在代码里随便用，
但要知道它们指"当前正在被处理的那个应用"，不是进程级单例：

| 宏 | 指向 | 用途 |
|----|------|------|
| `g_uiCtx` | 当前应用 `ctx` | 全局 UI 参数（scale/winW/winH/视觉参数/风格模板） |
| `g_layerStack` | `layerStack` | 悬浮窗栈：开窗/关窗/置顶/命中/布局记忆 |
| `g_winMgr` | `winMgr` | 输入路由 + 帧时序 + 文本输入系统（`g_winMgr.textInput()`） |
| `g_regions` | `regions` | 区域申请（滚动/裁剪/滚动条） |
| `g_dropdowns` | `dropdowns` | 下拉选择系统 |
| `g_splitters` / `g_sandboxes` | `splitters` / `sandboxes` | 分割器 / 沙盘系统 |
| `g_images` | 进程级 | 图片唯一入口 |
| `g_handlers` | 进程级 | 悬浮窗处理器注册表 |

---

## 2. 帧时序（谁在什么时候被调用——业务代码不参与时序控制）

每帧：宿主主循环 `for app : apps → app->frame()`（帧内自动设置 currentApp，
AppFwd 宏自动指向本应用）。`AppWindow::frame` 内部：泵事件 → Resize 适配链
（device resize → 逻辑尺寸 → `MainUI::resize` → `g_layerStack.rescale`）→
内容 update（`g_winMgr.handleInput` 等）→ 内容 render → `g_winMgr.frame(dev, dt)`。

`WindowManager::frame` 每帧自动执行（你不需要也不允许自己调）：

```
0. setAAEnabled          — SDF 抗锯齿总开关
1. updateFade            — 淡入淡出推进（dt 驱动，真实时间钳制 0~0.1s）
2. openPending           — 待打开队列统一建窗（帧内开窗必须走队列的原因）
3. PollColorPicker       — 颜色选择器目标注入
4. renderAll             — 分层渲染：全屏遮罩→chrome(阴影/底板/标题栏)→内容→滚动条→按钮→缩放手柄
5. renderBalls           — 悬浮球最后画（永远在最上）
6. endFrame ×4           — 区域/下拉/分割器/沙盘收帧（未续期自动失活）
7. flushDisposed         — 物理回收淡出完成的窗口
```

**铁律**：处理器回调内**不得当场增删窗口**——开窗用 `g_layerStack.pendingOpen(...)`，
关窗用 `g_layerStack.closeWindow(id)`（标记淡出，帧末物理删除，安全）。

主循环帧率节拍（main.cpp 单点消费，**申请制**，见 §3.6）：
- **最小化限帧**（`g_uiCtx.limitFpsMinimized`，默认开）：iconified 应用降到
  `UiContext::FPS_MINIMIZED`(4fps) 跳帧，恢复即全速；
- **自适应帧率总闸**（`g_uiCtx.adaptiveFps`，默认开）：关掉 = 申请的上限照旧、空闲不往下探；
- **底 UI 申请值**（`g_uiCtx.baseFrameCap60 / baseFrameMin`）：主界面自己的帧预算，
  封顶 60（可关 = 不限）/ 空闲下限默认 3（极低档）；
- **悬浮窗申请值**（`WindowConfig::frameMax/frameMin`）：每窗可各自申请，0/0 = 完全运行。

---

## 3. 新增悬浮窗（最常见任务，完整步骤 + 每个参数）

### 3.1 四步流程（不改系统任何文件）

1. `WinHandlers.h` 声明处理器函数（按需实现，空缺不注册）
2. `WinHandlers_*.cpp` 实现（见 §4）
3. `WindowConfig.h` 的 `WINDOW_CONFIGS[]` 加一行（见 3.2）；动态窗口用
   `RegisterWindowConfig(cfg)`（返回全局索引，id 重复返回 -1）
4. 打开：`g_winMgr.openWindow("id")` 或遍历回调内 `g_layerStack.pendingOpen(idx)`

### 3.2 WindowConfig 逐字段说明（聚合初始化，按位置填）

```cpp
{ "my_win", u8"我的窗口",
  WIN_DRAGGABLE | WIN_RESIZABLE | WIN_FLOATING | WIN_HAS_CLOSE,
  420, 340,           // defaultW, defaultH（逻辑像素）
  280, 220,           // minW, minH（逻辑像素，缩放下限）
  CLOSE_BUTTON_ONLY,  // closePolicy
  0,                  // contextId（原子分组，destroyContext 按组销毁）
  "handler_my_win",   // handlerName（注册表键）
  0,                  // overlayAlpha：0=无遮罩；>0.5 = 全屏半透明遮罩底
                      //   （输入屏障：遮罩吸收窗外点击/滚轮；多个遮罩窗只有栈顶画遮罩）
  {12,12,12,12},      // cornerRadii 四角圆角（左上/右上/左下/右下，逻辑像素，0=直角）
  LAYER_DEV,          // layer 归属层
  false,              // clickThroughToFront：聚焦时本次点击是否直达内容
  36.0f,              // titleBarH 标题栏高（逻辑像素；调试窗 32）
  false,              // dynamicTitle：true 时创建追加 " #实例id"（多实例窗）
  235.0f,             // panelAlpha 底板透明度 0~255（参考：标准235/设置230/调试240）
  100.0f,             // borderAlpha 外框描边透明度（0=不画；参考：标准100/设置60）
  2.0f,               // shadowBlurAdd 阴影层数加值（警告+3/标准+2/停靠0）
  20.0f,              // shadowAlphaAdd 阴影透明度加值 0~255（警告+30/调试+15）
  240.0f,             // titleBarAlpha 标题栏底透明度（标准240/调试245）
  14.0f,              // titleFontPx 标题字号（逻辑像素；标准14/调试13）
  22.0f,              // titleBtnSize 标题栏按钮边长（标准22/调试20）
  ANCHOR_TL,          // anchor 九宫格锚点（相对坐标系统，见 §5）
  0,                  // frameMax 活跃期帧率上限（0=不申请=完全运行，见 §3.6）
  0 },                // frameMin 空闲期帧率下限（0=不降；{30,3}=活跃30/空闲3）
```

**契约**：`WindowConfig` 是聚合初始化结构体，**新字段只能追加到末尾**，
禁止插中间（历史 bug：中间插字段导致所有调用点整体错位、字号随窗口位置变化）。

### 3.3 WindowFlags 全部 21 位

| 标志 | 作用 |
|------|------|
| `WIN_DRAGGABLE` | 可拖动（标题栏；无标题栏窗 = 整窗拖动） |
| `WIN_RESIZABLE` | 右下角缩放手柄（系统画+系统路由） |
| `WIN_FLOATING` | 悬浮窗 chrome：圆角+阴影+底板+标题栏 |
| `WIN_FULLSCREEN` | 全屏：自动铺满视口，rescale 自动跟随（窗内布局自理） |
| `WIN_TRANSPARENT` | 透明背景：不画任何 chrome，内容全自绘不裁剪（停靠窗用） |
| `WIN_NO_TITLE_BAR` | 无标题栏 |
| `WIN_AUTO_ZORDER` | 聚焦即置顶 |
| `WIN_CLICK_THROUGH` | 点击穿透（不参与命中） |
| `WIN_PINNED` | 固定最后绘制（实例级还有 topmost 可运行时切） |
| `WIN_HAS_CLOSE` | 标题栏显示关闭按钮（矢量 X，系统画） |
| `WIN_HAS_PIN_TOP` | 置顶按钮 |
| `WIN_HAS_FIX_SIZE` | 固定大小按钮（锁定位置+尺寸+禁缩放） |
| `WIN_HAS_FLOAT_BALL` | 悬浮球按钮（窗口收成球，点击球展开） |
| `WIN_HAS_COLLAPSE` | 折叠按钮（只留标题栏，内容自动隐藏） |
| `WIN_MODAL` | 模态（配 overlayAlpha>0 用：遮罩屏障，下方窗口不可交互） |
| `WIN_GAME_VIEW` | 游戏画面窗（预留） |
| `WIN_DOCK_HORIZONTAL / _VERTICAL` | 停靠窗（配合 WIN_TRANSPARENT） |
| `WIN_SIDE_TABS` | 侧边标签栏（side_settings 用） |
| `WIN_NO_SCALE_SYNC` | 尺寸不跟随系统缩放 |
| `WIN_MULTI_INSTANCE` | 允许多实例（默认单例：已存在则置顶复显） |

### 3.4 ClosePolicy / LayerId

| 值 | 语义 |
|----|------|
| `CLOSE_BUTTON_ONLY` | 仅关闭按钮/快捷键关 |
| `CLOSE_OUTSIDE_CLICK` | 点窗外也关（**仅全局栈顶生效**；side_settings 用） |
| `CLOSE_MODAL` | 模态：外部点击被遮罩吸收 |

| 层 | 语义（渲染从底到顶 = LAYER_SCENE→GLOBAL） |
|----|------|
| `LAYER_SCENE(0)` | 场景底（最先画，不参与浮窗命中） |
| `LAYER_PLAYER(1)` | 玩家级（Lua 插件窗，绑场景 context，切场景整组隐藏） |
| `LAYER_DEV(2)` | 开发级（绝大多数工具窗） |
| `LAYER_GLOBAL(3)` | 警告级（永远最上；不入布局记忆） |

### 3.5 打开/关闭/单例语义

- `g_winMgr.openWindow("id", aboveWinId = -1)` → 单例窗已存在则**置顶复显**
  （保留位置/状态，重新淡入），不存在则新建淡入。多实例窗
  （WIN_MULTI_INSTANCE）每次新建。`aboveWinId` = 相对层级（见 §3.8）：
  子窗显示在该实例之上；-1 = 不建立新关系。
- `g_layerStack.pendingOpen(configIndex, layerId=-1, aboveWinId=-1)` → 入队，
  帧末统一创建。**遍历窗口列表/处理器回调中禁止直接 createWindow**。
- `g_layerStack.closeWindow(id)` → 淡出后帧末物理删除（区域/下拉/分割器/沙盘
  状态由系统同步清理，业务零清理代码；指向它的相对层级关系一并清除）。
- 布局记忆：非模态/非警告窗自动存 `layout.json`（rememberLayout=true 时），
  相对坐标 rx/ry/brx/bry 随档，旧档案自动兼容派生。
  **相对层级不落档案**（运行期 id 关系），重启后由打开处重建。

### 3.6 帧预算申请（申请制，别自己 sleep）

系统的帧率节拍只有一个消费点（main.cpp），业务侧**只能通过申请表达需求**，
禁止在自己的回调里 sleep/限帧：

```cpp
// 方式 A：改自己的窗口配置（最常用）
//   WindowConfig 末尾两字段：frameMax（活跃上限）/ frameMin（空闲下限）
//   0/0 = 不表态（跟随别人）；{30,3} = 活跃最多 30、空闲可降到 3；
//   {-1,30} = 抢占满帧（高帧需求优先，其余区域按自身速率让步）
// 方式 B：底 UI（主界面）→ g_uiCtx.baseFrameCap60（封顶 60 开关）/ baseFrameMin
// 方式 C：运行时直报（系统级模块才用）
g_frameGov.request(key, core::FrameRequest{ /*maxFps*/30, /*minFps*/3, /*stepFps*/0 });
```

- **maxFps 三态（容易搞混，重点）**：`>0` 活跃上限；`=0` 不表态（谁要更高跟谁，
  自己不给节奏）；`<0` **明确抢占满帧**（只要本区域活跃，整机就不睡）。
  「游戏视图要无限高」用 `-1`，不是 `0`。
- **未申请（0/0）的窗在整机节拍里的位置（「拖滑条被降到 3fps」的修复）**：
  `loopTargetFps` 里 0/0 的区域——**活跃时跟随底 UI 的活跃上限**（baseFrameCap60
  开 = 60），**空闲时不表态**（不参与 max、不拉低别人）。不跟随的话，鼠标压在
  悬浮窗上时主界面按分区空闲降到 3fps，正在拖滑条的悬浮窗被一起拖到 3fps
  （333ms 一帧，滑条一格一格跳）——「我明明交互了却没升帧」就是这条漏了。
- **低帧率等待必须可被事件打断**：帧间隔 ≥ 25ms（≤40fps）时节拍用
  `Window::waitAll`（`glfwWaitEventsTimeout`，早醒直接出帧），不能用
  `sleep_until`——后者不可打断，空闲 3fps 时按下要干等 333ms，
  按下+抬起还会落进同一帧被边沿检测整帧吞掉。更快的节拍（<25ms）仍用
  纯睡眠：延迟本就十几毫秒，别被鼠标事件带着超频。
- **按住不放 = 持续活跃**：`handleInput` 的活跃判定含 `mouseDown`（任一键按住），
  不只认位置变化——拖滑条时手心停顿不该触发降帧。
- **区域与 key**：`key=0` 是底 UI（主界面），`key=窗口实例 id` 是各悬浮窗。
  活跃度按 key 独立记账：`WindowManager::handleInput` 只对「鼠标压着的/正在拖的/
  正在点的/滚轮下的」区域 `markActive`，键盘与字符流记底 UI；窗口淡入淡出等
  自身动画也算该区域活跃。
- **方案1 `g_uiCtx.regionIdle`（默认开）**：关掉 = 退回全局口径（任一区域活跃 →
  全体活跃），此时一碰底 UI 会把申请满帧的窗一起带醒。
- **方案2 `g_uiCtx.baseFrameCap60`（默认开）**：底 UI 申请 {60, baseFrameMin}；
  关掉 = 底 UI 上限 0（不限，把帧数让给高需求窗）。
- **整机节拍 = max(各区域目标)**（`loopTargetFps`）：任一区域要满帧 → 整机满帧，
  其余区域按自身空闲速率让步；全部窗口最小化 → 按 `FPS_MINIMIZED`(4fps) 空转。
- **取舍**：3fps 下限意味着帧间隔 333ms，「按下即抬起」的快速点击可能落进同一帧被吞；
  需要精确点击的界面把最低帧率调到 10/30。
- **定时器精度**：`platform/TimerPrecision`（`timeBeginPeriod(1)` RAII）在 main 入口
  构造一次。不加它，Windows 默认 15.6ms 粒度会让 `sleep_until(33ms)` 实际睡 46ms
  （30fps 目标实测只有 21.7fps）——这是「目标帧率对不上」的第一嫌疑点。

### 3.7 模板窗清单（直接可用的成品，别重写）

| 配置 id | handler | 形态 | 说明 |
|---|---|---|---|
| `about` | `handler_text_card` | 520×380 无标题栏模态卡 | 版权：accent 标题 20px + 分隔线 + 正文 5 行(15px/行距30) + 底部居中「关闭」 |
| `login` | `handler_account` | 380×360 无标题栏模态卡 | 账号/密码（真输入）+ 显示密码 + 记住登录 + 登录/注册新账号 |
| `register` | `handler_account` | 380×400 无标题栏模态卡 | 账号/密码/确认密码 + 显示密码 + 无密码账号 + 注册/返回登录 |
| `settings` | `handler_settings` | 713×486 无标题栏浮窗（F4） | **参考引擎版式**：左侧导航 + 分组卡片 + 滚动/折叠/下拉；三页 基础/画面/控件（内核演示，不铺项目选项） |

两条新增契约（改这两族时只动一处）：
- **文字卡片族**：内容表在 `ui/win/WinHandlers_Template.cpp` 的 `text_card::kCards[]`。
  新增「公告/协议/下载」这类卡片 = 加一条内容 + 配置表加一行 `handler_text_card`，
  零绘制代码改动；`layout()` 是标题/分隔线/关闭按钮的唯一几何来源。
- **账号卡片族**：`account_card::layout(win, mode)` 一次算齐输入框/勾选/按钮/提示行；
  登录与注册靠 `modeOf(win)`（config id）分叉，同一条绘制路径。
  输入焦点一律 `g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, edit)`，
  掩码/光标由 TextInputSystem 与本模块 `masked()` 单源处理，**禁止自绘文字光标**。
  窗口切换（登录⇄注册）必须走 `g_layerStack.pendingOpen(idx)`，不要在命中回调里
  直接 createWindow（遍历中建窗会破坏物理序）。
- **设置窗（参考版式）**：`ui/win/WinHandlers_Settings.cpp`，页表 = `gset::PAGES[]`
  （内核只保三页：基础/画面/控件；项目自己的页往表里加一项 + `buildRows` 加一个
  case 即可）。版式常量全在 `gset::metrics`，几何单源 `layout()` / `layoutContent()`
  （渲染/悬停/点击共用），滚动走 RegionSystem、下拉走 DropdownSystem，
  **禁止在本模块自画滚动条或下拉浮层**。行类型只有五种：
  `RK_SLIDER / RK_TOGGLE / RK_DROPDOWN / RK_CHECKS / RK_HINT`，
  加一项 = 行表加一行（改值目标即可，绘制零改动）。

### 3.8 相对层级（只高于来源窗，2026-11-17）

**用途**：调色板、数字键盘这类「从某个窗里打开的子工具」，必须永远显示在
打开它的来源窗之上；即使来源窗被图钉置顶，也不能把子工具盖掉。但子工具
**不做全局最高、不跨 LayerId**——警告级仍永远最上，来源窗上方本来就有别的
置顶窗时，子工具仍在那扇窗之下。

**排序三层（§2.2 presentationOrder 单源）**：

```
LayerId 层序（硬边界） → 层内展示带（普通带 → 置顶带） → aboveRefId 点对点约束
```

约束的插入位置 = **参考窗正上方**（不越过参考窗上方已有窗口）。多条约束
（A>B>C）迭代到不动点；跨层/自引用/成环在入口拒绝。

**接入（两行）**：

```cpp
// A. 非遍历回调：直接打开（第二个参数 = 来源窗实例 id）
g_winMgr.openWindow("color_picker", win.id);

// B. 处理器回调/遍历窗口列表：帧末统一创建
g_layerStack.pendingOpen(FindWindowConfigIndex("color_picker"), -1, win.id);

// 运行时改绑 / 解除（同层、防成环；-1=解除）
g_layerStack.setAboveRef(childId, refId);
g_layerStack.setAboveRef(childId, -1);
```

**规则**：

- 关系是**运行期 id 数据**：不写 WindowConfig（配置只描述静态归属层）、
  不写 `layout.json`；来源窗物理回收时 `clearAboveRefsTo` 自动清除。
- `aboveWinId` 必须是**已存在的实例 id**；同一帧新建来源窗+子窗时，
  `pendingOpen` 按队列顺序执行，子窗要排在来源窗之后（或分两帧）。
- 单例窗复显时传 `aboveWinId` 会更新关系；传 `-1` **保持**原关系
  （避免从按钮墙单独打开一次就把子窗从父窗上拆下来）。
- 渲染、`hitTest`、`topWindow`、`topOverlayBarrier` 全部读
  `LayerStack::presentationOrder`；**禁止再写第二套 z 序**。
- 图钉 `topmost` 只决定「置顶带」，不再能压住带相对层级的子窗；
  点击被图钉压住的下层窗时，若 `bringToFront` 无法真正置顶，本次点击
  放行直达内容（否则该窗永远点不动）。
- 验证入口：`--zabove theme_studio:color_picker --winsize 800x600 --shot ztest`
  （打开来源窗→模拟误触图钉→按相对层级打开子窗）。

完整操作说明见根目录 `操作文档-悬浮窗相对层级.md`。

---

## 4. 悬浮窗处理器（WinHandler 六回调）

```cpp
struct WinHandler {
    void (*render) (RenderDevice* dev, WindowInstance& win, float alpha);
    bool (*click)  (WindowInstance& win, const Vec2& m);   // 返回 true=已消费
    void (*hover)  (WindowInstance& win, const Vec2& m);
    void (*drag)   (WindowInstance& win, const Vec2& m);   // 可选
    void (*release)(WindowInstance& win, const Vec2& m);   // 可选
    bool (*wheel)  (WindowInstance& win, const Vec2& m, float delta); // 可选
};
```

注册：`RegisterAllWindowHandlers()`（HandlerRegistry.cpp）里加一行：
`g_handlers.registerHandler("handler_my_win", {renderMy, clickMy, hoverMy, nullptr, nullptr, nullptr});`

**规则**：
- **只画内容**：底板/标题栏/按钮/滚动条/裁剪/遮罩全部系统画。你的 render 从
  `win.x + 内边距*scale` 开始排内容。
- **布局单源化**：每模块一个 `layout(win)` 函数算全部矩形，render/click/hover
  三处共用同一次几何计算——禁止三处各算一遍（历史教训）。
- **命中**：click 里自己判"点在哪个矩形上"（矩形来自 layout 单源），命中返回
  true，未命中返回 false（系统继续路由）。**内容外的空白点击系统自动消费**。
- **拖拽控件**（滑条/色板）必须成对注册 drag+release：click 返回 true 后系统把
  按住移动转发给 drag、松手转发给 release；漏 release = 拖拽标志不复位。
- **模块私有状态**：`auto& st = win.getState<MyState>();`（shared_ptr 堆分配，
  地址终生稳定，可安全存 EditText 等被系统持指针的状态）。
- **文本输入不经处理器**：见 §8。
- `alpha` 参数：淡入淡出当前值，画内容时乘进颜色。

---

## 5. 相对坐标 + 九宫格锚点系统（悬浮窗定位唯一方式，2026-11-11 收编）

### 5.1 语义

- 视口 X/Y 归一化 **0~1**（0.5 = 正中），`relX/relY` 是窗口位置**唯一真值**；
  像素 `x/y` 是派生缓存。
- 锚点指"窗口上与锚点同名的那一点"钉在 relX/relY 处：
  `ANCHOR_CENTER + (0.5,0.5)` = 窗口**中心**钉在视口正中；
  `ANCHOR_TL + (0.1,0.1)` = 窗口**左上角**钉在视口 10%,10% 处。

| GridAnchor | 窗口对齐点 |
|------------|-----------|
| `ANCHOR_TL`(默认) / `ANCHOR_TOP` / `ANCHOR_TR` | 左上角 / 顶边中点 / 右上角 |
| `ANCHOR_LEFT` / `ANCHOR_CENTER` / `ANCHOR_RIGHT` | 左边中点 / 窗口中心 / 右边中点 |
| `ANCHOR_BL` / `ANCHOR_BOTTOM` / `ANCHOR_BR` | 左下角 / 底边中点 / 右下角 |
| `ANCHOR_FREE`(=-1) | **申请制旧路径**：绝对像素定位 + rescale 像素比例映射（旧行为）。申请必须在配置表该行就近写理由注释 |

### 5.2 系统自动做的事（业务零代码）

- 开窗：配置表 anchor 决定默认相对位。`ANCHOR_CENTER` → (0.5,0.5) 正中；
  其余锚点 → 相对级联（X 0.08 + 序号×0.02，Y 0.06 + 同步进，分辨率无关）。
- 窗口大小/分辨率/最大化/UI 缩放变化：`LayerStack::rescale` 自动按 rel 重排
  窗口与悬浮球（不再有像素比例映射跑位问题）。
- 布局记忆随档 rx/ry/brx/bry。

### 5.3 业务唯一义务

任何**你自己改写窗口像素位置/球位置**的代码（自定义拖拽、吸附、对齐逻辑），
改完必须紧跟一句回写，否则下次 resize 会跳回旧相对位：

```cpp
w->x = ...; w->y = ...;
w->syncRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);      // 窗口
w->ball.x = ...; w->ball.y = ...;
w->syncBallRel((float)g_uiCtx.winW, (float)g_uiCtx.winH);  // 悬浮球
```

反向（相对 → 像素）一律 `w->applyAnchor(W, H)` / `w->applyBallAnchor(W, H)`，
禁止手写 `relX * winW` 之类的散写换算。

---

## 6. RegionSystem 三段式（一切滚动内容唯一写法）

```cpp
// ① 申请（屏幕绝对坐标；x/y 相对窗口左上角的偏移也要用屏幕像素！）
RegionHandle h = g_regions.begin(dev, win,
    { win.x + 16.0f*scale, win.y + 40.0f*scale,
      200.0f*scale, 300.0f*scale, /*tabId*/0, "my_list" });
  // ② 在区域内画（cy 起排 = clipY - scrollY；行内容用 h.contentW，不要用视口宽）
  float cy = h.clipY - h.scrollY;
  for (行 : 行s) { drawRow(dev, {h.clipX, cy, h.contentW, 32.0f*scale}); cy += 36.0f*scale; }
g_regions.end(dev, h, /*内容总高*/cy - (h.clipY - h.scrollY));
```

**RegionRequest 字段**：`x,y,w,h`（屏幕像素）/ `tabId`（非当前 tab 整组隐藏，
不响应不渲染）/ `id`（窗口内唯一，滚动位置按此跨帧续期——**id 撞车 = 两个区
共滚一个容器**）。

**RegionHandle 只读字段**：`valid` / `clipX,clipY,clipW,clipH`（可视区）/
`scrollY`（系统维护，你只拿来平移）/ `contentW`（已预留滚动条宽度的可用内容
宽——行宽用它，用视口全宽会被滚动条压住）/ `hasScrollbar`。

**系统自动**：滚轮路由、scrollY clamp、滚动条绘制+拖拽+hover、嵌套裁剪、
tab 整组隐藏、缩放自适应、帧末未续期失活。
**禁止自写**：`pushScissorRect` 手动裁剪、自画滚动条、自算 `clamp(scrollY…)`、
自判鼠标超界。查询接口：`g_regions.getScroll(winId,id)` / `getContentW(winId,id)`
（交互期命中测试用）。

页面里同理，只是把 `win` 换成 `env.vwin()`（虚拟窗，视口=页面可用区）。

---

## 7. DropdownSystem（全引擎下拉唯一实现）

```cpp
// render 期声明 + 画按钮：
static const char* kOpts[] = { u8"系统默认", u8"方形", u8"圆润" };
g_dropdowns.draw(dev, win, {
    /*btnRect*/     Rect(...屏幕绝对...),
    /*items*/       kOpts, /*itemCount*/ 3, /*selected*/ st.idx,
    /*target*/      &st.idx,          // 改选自动写值；null=业务自理
    /*dirty*/       &st.dirty,        // 值变化置 true（可选）
    /*id*/          "dd_style",       // 窗口内唯一！撞 id = 状态互相覆盖
    /*itemH*/       0, /*font*/ nullptr,
    /*upBound,downBound*/ 0, 0,       // 弹出约束区屏幕 y；0=不约束
    /*fontSize*/    0 }, alpha);      // 0=按控件高自动换算
// render 末尾（内容画完后）画展开浮层：
g_dropdowns.renderPopups(dev, win, alpha);
// click / hover / wheel 回调开头各调一次交互函数：
auto hit = g_dropdowns.handlePress(win, m);   // hit.consumed==true 则 return true
g_dropdowns.updateHover(win, m);
if (g_dropdowns.handleWheel(win, m, delta)) return true;
```

系统自动：按钮三态、展开收起、越界翻转、列表裁剪滚动、迷你滚动条、打开定位
选中项、吞点击防穿透、全引擎同时只开一个、帧末失活。
**禁止**：自画下拉按钮、自管展开 bool、自写列表裁剪滚动。
**契约**：DropdownRequest 聚合初始化，新字段只能尾部追加（曾因中间插 fontSize
全员错位）。id 唯一性只在同一窗口内要求。

---

## 8. TextInputSystem（全引擎输入框唯一认知，业务接入三行）

```cpp
// ① State 里声明（挂 getState<T>/pageState<T>，堆稳定）：
EditText edit{ u8"请输入", 64, TEXT_ANY };
// ② click 命中输入框矩形时申请焦点（可选鼠标定位光标）：
g_winMgr.textInput().requestFocus(TEXT_OWNER_WINDOW, win.id, edit);
g_winMgr.textInput().placeCaret(edit, 框矩形, m.x);
// ③ render 画框（focused 态从 edit 读）：
wctl::drawInput(dev, r, edit.buf.c_str(), edit.placeholder.c_str(),
                edit.focused, sys.caretOn(), alpha, 12.0f,
                edit.focused ? edit.caret : -1);
// 提交：edit.onCommit = [](const std::string& v){ ...解析写值... };
```

- `TextFilter`：`TEXT_ANY` 任意 / `TEXT_INT` 纯数字 / `TEXT_HEX` hex+# / `TEXT_NUM`
  数值(小数点+负号) / `TEXT_IDCARD` 0-9X（小写归一大写）。
- 系统自动：焦点切换时旧框**自动提交**、点击他处 blurAll 提交、Enter 提交、
  Esc 放弃恢复 orig（不回调）、退格 UTF-8 安全删、光标 500ms 真实时间闪烁、
  方向键/Home/End/Delete 状态机（长按连发）、悬垂校验（焦点窗口销毁静默清）。
- **禁止**：自己收 `Char` 事件拼字符串、自己画光标、自己管焦点 bool。

---

## 9. WindowButtons（wbtn）与标题栏避让

- 标题栏按钮/缩放手柄**系统画+系统路由**，业务零参与（flags 开关即可）。
- **唯一要记住的**：内容要排到标题行右侧时，右边界 =
  `win.x + win.w - wbtn::rightButtonsWidth(win)`（返回右侧按钮列实际占宽，
  按钮增减自动跟随）。硬减固定像素 = 被关闭键压住（历史 bug）。
- 标题栏高：`wbtn::titleBarHeight(win)`（配置 titleBarH 驱动，别硬编码 36）。
- 图钉按钮 = `topmost` **只决定置顶绘制带**，不改变命中/栈顶顺序（三者同源）；
  它压不住带相对层级的子窗（§3.8），也不再让被压住的下层窗「永远点不动」。

---

## 10. 共享控件库（wctl / pctl）——禁止自画按钮边框、自测命中

**wctl**（悬浮窗内容）：`drawTextScaled`(逻辑字号) / `drawBtn`(主按钮) /
`drawBtnSecondary`(次按钮) / `drawProgress` / `drawInput` / `drawCheck` /
`drawToggleOn` / `drawSlider`(t∈[0,1]，取值用 `sliderValueAt(groove, x)`) /
`drawSliderValue` / `textPxForCtrl`(屏幕像素高→逻辑字号) / `inputTextRect` /
`caretXFromByte` / `byteFromCaretX`。

**pctl**（页面内容）：`drawTextCentered/Left/Right` / `drawTabItem` /
`drawSideItem` / `drawSegItem` / `drawInputBox` / `drawStepper` / `drawFocusGlow` /
`drawGradientArc` / `drawCircularProgress` / `drawProgressBar` / `drawToggle` /
`drawSliderFull`。

规则：
- 颜色全部主题色驱动（`currentColors()`），**禁止裸数值颜色**。
- 风格编号体系（StyleTpl.h）：代码里传 `id=0` = 跟随全局 `g_uiCtx.xxxStyle`
  （用户在主题工作室调）；1=系统默认、2..N=变体。`g_uiCtx` 各 style 字段存
  **内部 0 基渲染值**，下拉**显示**用 `StyleTpl.h NAMES[1..N]`（1 基游戏 ID）。
- 新绘制原语四步：`RenderDevice.h` 纯虚 + GLDevice 实现 + VKDevice 实现 +
  wctl/pctl 包装。业务禁止摸 GL/VK 原生 API。
- **滑条/进度填充只能用「起点端圆角」原语**：`wctl::drawFillGradientH` /
  `drawFillSolidH`（内部走 `drawCornerRadiiGradientRectH`）。填充从轨道左端生长，
  左端继承胶囊圆角、右端随进度保持直角（满进度才两端圆）。老画法是
  「直角/四角同圆填充 + 两端补圆」，会把轨道左圆角整块盖成方角，视觉上像
  「圆角跑到右边」——内核模板时期带下来的缺陷，已全量替换（默认滑条、
  值-圆柄族、进度条、pctl::drawSliderFull）。新增控件照这条走，禁止自画填充。

---

## 11. ImageSystem（图片唯一入口）

```cpp
const ImageTex& tex = g_images.load(dev, "assets/images/orb/setting.png",
                                    (int)(显示像素*2.0f) /*maxPx，0=原尺寸*/);
g_images.draw(dev, tex, dstRect, alpha, tint);   // tint 乘算：白图标→主题色
```

- 抗锯齿默认全量（面积平均预缩 + 1px 羽化 + 线性采样）。**关闭是申请制**：
  单图 `load(..., /*aa=*/false)`（就近写理由注释：像素风/二维码/整像素对齐），
  全局 `g_uiCtx.imgAA=false`。
- 缓存键含设备维度；设备重建 `releaseAll()` 已由系统兜底。
- **禁止**：自写 `stbi_load + createTexture + drawTriangles` 三件套。
  全局搜 `createTexture(` 只允许 ImageSystem / Font / Background 三处。

---

## 12. 主界面页面开发（PageConfig + PageHandler）

1. `PAGE_CONFIGS[]` 加一行：`{ id, title(tab文字), icon(头部大图标), desc(描述行), handlerName }`（tab 顺序=数组序）
2. 实现 `PageHandler` 六回调（按需，空缺不调）：
   `render(PageEnv&)` / `click(PageEnv&, m)→bool` / `hover(PageEnv&, m)` /
   `drag` / `release` / `collect(string&)`（固定文案预热字体图集）
3. `RegisterAllPageHandlers(reg)` 里 `reg.registerHandler("page_xxx", {...})`

**PageEnv 字段**：`ui`（框架指针，禁止反向驱动框架）/ `dev`（render 有效，
**交互期为 null——click/hover/drag 内禁止绘制**）/ `content`（内容面板可用区，
逻辑坐标）/ `dt`（秒，真实时间）/ `vwin()`（RegionSystem 虚拟窗）/ `scale() /
font() / smallFont() / bigFont()` / `state<T>()`（页面私有状态，按页隔离）。
hover 收到 `m=(-1e9,-1e9)` = 约定"离开清空 hover 态"。

框架（tab 条/底栏/内容面板）MainUI 全画好，页面只画 content 区域内的东西。
页面滚轮/滚动条走 `g_regions.begin(dev, env.vwin(), ...)`，与悬浮窗同一套机制。

---

## 13. 应用窗口级 API（开新应用窗口 / 内容处理器）

```cpp
// 帧内任意时刻填请求，帧末宿主统一建窗（遍历中不改容器铁律）：
NewAppRequest r;               // w,h 尺寸 / x,y 屏幕位置(-1=父级联偏移) /
r.content = "test";            // 内容处理器名（注册表按名分发）
r.parentId = 父app->id();      // 父关子关；-1=独立
r.allowSuspendWindows = false; // 子窗禁悬浮窗（该应用内悬浮窗全停）
r.w = 800; r.h = 600;
app->requestNewApp(r);

// 新内容处理器（让新窗口画完全不同的内容）：
AppContentHandler h{
    "my_content",
    /*init*/    [](AppWindow* app){ app->setContentData(new MyView(app)); },
    /*shutdown*/[](AppWindow* app){ delete (MyView*)app->contentData(); app->setContentData(nullptr); },
    /*resize*/  ..., /*update*/(app, in){...}, /*render*/(app, dev){...},
    /*collectText*/... };
registerAppContent(h);
```

默认 `"main"` = 复用主界面绘制（新窗口打开即完整 UI）。处理器无状态跨应用共享，
私有态放 `app->contentData()`。热键见 §14（AppWindow::buildKeyBindings 统一注册表）。

**AppWindow::createApp / AppManager::createApp 参数**：
`(w, h, title, backend, snap=nullptr, content="main", parentId=-1,
  allowSuspendWindows=true, frameMode=0)`——frameMode 0=系统边框 / 1=完全自绘
（自绘标题栏+8 向缩放+圆角，切换需快照重启全部应用）。

**快照迁移**：F2 切后端 / renderRes 改档 / 边框切换 → 全部应用打 AppSnapshot
整体迁移（悬浮窗/区域/下拉/分割器/沙盘状态、父子关系、标题全保留）。
你新增的窗口若要跨 F2 存活，实例态已随 LayerStack 自动迁移，无需额外字段。

---

## 14. 热键（KeyRouter，唯一实现）

```cpp
// AppWindow::buildKeyBindings() 里加一行（键码用注释标语义）：
bind({293 /*F4*/, KMOD_NONE, [this]{ winMgr.openWindow("settings"); return true; },
      KSCOPE_ALL, {}, u8"打开设置" });      // A 档：全局必填 reason
bind({295 /*F6*/, KMOD_NONE, [this]{ requestNewApp(); return true; },
      KSCOPE_ALL, {}, u8"新应用窗口" });    // 原 F4 建窗已让位给设置
bind({256 /*Esc*/, KMOD_NONE, ..., KSCOPE_ONLY, {"start","game"}, nullptr }); // C 档
```

- `KeyBinding`：`key`(GLFW 键码) / `mods`(只比 Ctrl/Shift/Alt) / `act`(返回
  bool：false=这次不接，链条继续) / `scope`(KSCOPE_ALL / KSCOPE_ONLY) /
  `contents`(白名单=内容页 name) / `reason`(A 档必填)。
- 判定链：文本输入有焦点 → 整链让位；按表序匹配「键+修饰+作用域」；未命中**丢弃，无隐式全局兜底**。
- **红线**：页面/处理器出现 `if (in.keyPressed(...))` 散写热键即违规。
  全局搜 `keyPressed(` 只允许 Input / KeyRouter / TextInputSystem 三处。

---

## 15. UiContext 全参数速查（g_uiCtx，系统 chrome 单源）

| 参数 | 用途 |
|------|------|
| `scale / winW / winH` | 单位契约核心（§1.3） |
| `font / smallFont / bigFont` | 三档字体指针 |
| `sdfAA / baseAA / floatWinAA / imgAA` | 四个抗锯齿开关（SDF总/主界面/悬浮窗+球/图片） |
| `radiusScaleUser / shadowStrength / thicknessUser` | 圆润/阴影/线宽乘子；派生公式唯一在 UiContext：`borderWidth()=1×thickness×scale`、`shadowBlur()=2`、`shadowAlpha()=30/255×strength`、`radiusScale()=user`——**任何窗口模块禁止自存这些派生值** |
| `checkboxShowTick / circGrad / textAutoFit(+Log)` | 勾显隐 / 圆形进度渐变 / 文本超界自动缩小 |
| `switchStyle / sliderStyle / ballStyle / splitterStyle / scrollbarStyle / btnStyle / checkStyle / dropdownStyle / switchExtra / tabStyle / sideStyle / segStyle / inputStyle / progressStyle / orbStyle` | 各控件「内部 0 基渲染值」模板编号（显示名查 StyleTpl.h；枚举语义见 StyleTpl.h 注释） |
| `uiScaleUser` | 全局页面缩放（0.8~1.5），改后 MainUI 自动 resize 全链生效 |
| `renderRes / renderResDirty` | 渲染分辨率档（0=跟随窗口，1..6=360p..4K）；置 dirty 后宿主快照重启生效 |
| `threadMode / threadModeDirty` | 渲染线程模式 0..3（帧末 pause 段内生效） |
| `windowFrame / windowFrameDirty / appTitleBarH / windowRound / fullscreenHideBar` | 应用窗口边框模式 / 自绘标题栏占位高 / 圆润值 / 全屏隐藏顶栏 |
| `rememberLayout` | 悬浮窗布局记忆总开关（默认关） |
| `limitFpsMinimized / adaptiveFps` | 最小化限帧（4fps）/ 自适应帧率总闸（默认双开；常量单源 `FPS_MINIMIZED=4`；开关在「其他」页「应用窗口」区） |
| `baseFrameCap60 / baseFrameMin` | 底 UI 帧预算申请（封顶 60 开关，默认开；下限默认 3 = 空闲极低档；「其他」页「空闲最低帧率」值按钮写 min；详见 §3.6） |
| `regionIdle` | 方案1 区域独立降帧（默认开）：每窗各自记空闲，鼠标只唤醒它压着的区域；关 = 全局口径 |
| `frameId / fps / frameMs(+Hist)` | 运行时统计（周期动画禁用 frameId，用真实 dt） |
| `mouseX / mouseY / mainTabSel` | 输入/主界面镜像（调试展示用） |
| `pageScale(h)` | 页面布局缩放单源（逻辑高/600×uiScaleUser，下限 0.5） |

主题色：一律 `ThemeColors& c = currentColors();` 现读现用（35 套主题自动适配）。
新颜色 = ThemeColors 加字段 + 35 套主题 JSON 补值 + `ColorItemMember` 55 色表登记；
**禁止局部常量色**。

---

## 16. AI 高频乱写行为对照表（检查自己）

| 乱写（违规） | 正确做法 |
|--------------|---------|
| `if (mouse.x > btn.x && …)` 自测标题栏/系统按钮命中 | 系统已路由；内容命中用 layout 单源矩形 |
| 自画按钮边框/三态 | `wctl::drawBtn / drawBtnSecondary / wbtn` |
| 自画滚动条 / 手动 pushScissor / 自己 clamp scrollY | `g_regions.begin/end` 三段式 |
| 自写下拉（展开 bool + 列表循环 + 裁剪） | `g_dropdowns.draw + renderPopups + 交互三函数` |
| 自己收 Char 拼输入框 / 自画光标 | `TextInputSystem` 三行接入（§8） |
| `in.keyPressed(...)` 散写热键 | KeyRouter 注册表加一行（§14） |
| `stbi_load + createTexture` 自传纹理 | `g_images.load/draw`（§11） |
| 裸数值颜色/尺寸/字号 | 主题字段 + 派生公式 + `×g_uiCtx.scale` |
| 处理器里直接 `createWindow` | `pendingOpen`（帧末统一建） |
| 窗口位置手算像素、存像素当真值 | 相对坐标 + anchor；改像素必跟 `syncRel`（§5） |
| 内容右侧排布用视口全宽 | 右边界 `- wbtn::rightButtonsWidth(win)`；行宽用 `h.contentW` |
| 多个下拉/区域共用同一 id | id 窗口内唯一（状态按 id 续期，撞 id = 状态互覆盖） |
| 聚合初始化结构体中间插字段 | 只能末尾追加（全项目契约） |
| 动画用帧计数/假设 60fps | `dt`（steady_clock 真实时间，钳 0~0.1s） |
| 跨帧存窗口指针/迭代器 | 存 `id`，用 `findWindow(id)` 现查；状态挂 `getState<T>()` |
| 业务代码 `std::thread/mutex` | 线程系统收编（现引擎默认单线程直通，业务禁止自创线程） |
| 逻辑像素/屏幕像素混用 | 单位契约（§1.3）；换算只有 `×scale` 一个因子 |
| 改 WindowManager/LayerStack/RegionSystem 加业务特判 | 系统缺能力先补系统；业务只加表项+处理器 |
| `if(config->id=="xxx")` 分支 | 配置表驱动，零特判 |
| 子工具被图钉窗压住 → 偷偷改成全局置顶/提升 LayerId | 相对层级 `aboveWinId` / `setAboveRef`（只高于来源窗，§3.8） |
| 渲染、`hitTest`、`topWindow` 各写一套 z 序 | 统一读 `LayerStack::presentationOrder`（视觉序=命中序） |

---

## 17. 编译与验证

```bash
# 工具链唯一指定：MinGW（C:/Users/mn/mingw64），生成器 Ninja（g++ 不在 PATH，须显式指定）
cmake -S <项目根> -B <项目根>/0-Release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=C:/Users/mn/mingw64/bin/gcc.exe \
  -DCMAKE_CXX_COMPILER=C:/Users/mn/mingw64/bin/g++.exe
cmake --build <项目根>/0-Release
# Debug 同上换 0-Debug / Debug；两次都必须零错误零警告
```

项目改名/移动后编译报 "CMakeCache directory different"：删构建目录里的
`CMakeCache.txt`、`CMakeFiles/`、`build.ninja`、`.ninja_*`、`cmake_install.cmake`
后按上面命令重新配置（**禁止**为编译改业务代码）。

验证清单（改完必跑）：双编译零警告 → 启动冒烟（主界面/fps/截图）→ F2 切后端
快照迁移无丢失 → 滚轮全走系统滚动条 → 中文路径资源加载 → 删除类改动全局搜
符号零残留。

---

*本文件由 4 份文档合并压缩（2026-11-11），原文在 `Plume-UI/历史文档/`。
改系统接口/新增派发点时同批更新本文件与 `Plume-UI/想法.md`。*
