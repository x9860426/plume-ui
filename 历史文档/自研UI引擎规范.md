# 自研UI引擎规范

> 参考实现：`E:\工作区\1-自研UI\988-\src`（60文件、约6500行）
> **使用手册（AI 必读）**：`E:\0-workspace\0-UI engineering\Plume-UI\引擎使用手册-AI必读.md`
> ——逐参数/逐回调讲清业务侧怎么写、系统派发了什么、违规对照表；与代码同步维护。

---

## 1. 三类模块

引擎代码分为三类模块，职责严格分离，不可越界。

### 1.1 计算模块（业务/扩展代码）

**职责**：写"画什么"和"怎么交互"。

**包含**：
- `WinHandlers_*.cpp` — 悬浮窗处理器（八回调：render/click/hover/drag/release/text/blur/wheel）
- `Pages_*.cpp` — 页面处理器（六回调：render/click/hover/drag/release/collect）
- `AppContentHandler` — 子窗口内容处理器

**约束**：
- 不直接操作裁剪、滚动、滚动条——向规范模块申请区域
- 不直接调用 GL/VK API——通过渲染模块抽象接口
- 不自画按钮边框、不自测命中——用统一按钮系统
- 不写裸数值——从 UiContext/ThemeColors 读取

### 1.2 规范模块（系统派发）

**职责**：处理所有通用行为，业务代码只需声明意图。

**包含**：

| 子系统 | 文件 | 派发内容 |
|--------|------|----------|
| RegionSystem | `ui/win/RegionSystem.h/.cpp` | 区域申请、裁剪、滚动、滚动条、标签组隐藏、缩放自适应 |
| DropdownSystem | `ui/win/DropdownSystem.h/.cpp` | 下拉选择（按钮三态/展开收起/自适应翻转弹出/裁剪滚动/迷你滚动条/打开定位选中项/吞点击防穿透/单开/帧末失活） |
| WindowManager | `ui/win/WindowManager.h/.cpp` | 输入路由（点击/移动/释放/滚轮/快捷键）、帧时序、淡入淡出 |
| LayerStack | `ui/win/LayerStack.h` | 分层渲染、物理序=栈序、场景切换整组隐藏、布局记忆 |
| WindowConfig | `ui/win/WindowConfig.h` | 窗口配置表（静态+动态注册）、查找分发 |
| PageConfig | `ui/page/PageConfig.h` | 页面配置表 |
| HandlerRegistry | `ui/win/HandlerRegistry.h` | 处理器按名查找分发 |
| PageHandlerRegistry | `ui/page/PageHandler.h` | 页面处理器按名查找分发 |
| UiContext | `ui/win/UiContext.h` | 全局UI参数 + 派生公式（单源计算） |
| ThemeColors | `ui/Theme.h` | 主题颜色 50+字段，35套主题 |
| WindowButtons | `ui/win/WindowButtons.h` | 统一按钮系统（三态+命中+动作） |
| TextInputSystem | `ui/win/TextInputSystem.h` | 焦点路由、字符流、光标闪烁、快捷键豁免 |
| AppManager | `app/AppWindow.h` | 多应用窗口生命周期、快照迁移、内容分发 |

### 1.3 渲染模块（底层抽象）

**职责**：屏蔽 GL/VK 差异，提供统一绘制接口。

**包含**：

| 子系统 | 文件 | 职责 |
|--------|------|------|
| RenderDevice | `render/RenderDevice.h` | 纯虚接口：清屏/画矩形/贴图/圆角/裁剪栈/SDF参数 |
| GLDevice | `render/gl/GLDevice.h` | OpenGL 3.3 实现：MSAA离屏FBO、帧内合批 |
| VKDevice | `render/vk/VKDevice.h` | Vulkan 1.3 实现：离屏MSAA→resolve→blit |
| RenderThread | `render/RenderThread.h` | 四种线程模式、双缓冲packet池、pause/resume协议 |
| FramePacket | `render/FramePacket.h` | 帧命令流录制/回放（双后端逐位一致验证） |

**约束**：
- 业务代码禁止摸 GL/VK 原生 API
- 新绘制能力 = RenderDevice 接口加方法 + GL/VK 各实现一次 + wctl 包装

---

## 2. 系统派发机制

> 通用方法论（派发三段式、判定标准、实现要点）见《全项目类型/系统派发规范.md》；本节为引擎落地。

### 2.1 RegionSystem 三段式（核心派发）

计算模块向规范模块"申请一块区域去渲染"：

```
RegionHandle h = regions.begin(dev, win, req);   // 1. 申请区域 + 系统设裁剪
  ...                                            // 2. 在区域内自由绘制（越界自动裁剪）
regions.end(dev, h, contentH);                   // 3. 归还区域 + 系统恢复裁剪 + 自动滚动条
```

系统在 begin/end 之间自动完成：

| 行为 | 说明 |
|------|------|
| 裁剪 | `pushScissorRect`/`popScissorRect` 嵌套栈，内容越界自动剪掉 |
| 滚动 | 滚轮事件自动路由进区域，`scrollY` clamp 到 `[0, maxScroll]` |
| 滚动条 | `contentH > viewH` 自动生成（4px圆角轨道 + accent滑块 + hover高亮） |
| 标签组隐藏 | `tabId != tabSel` 的区域不响应交互、不渲染 |
| 缩放自适应 | renderRes 档位变化时区域布局自动适配 |
| 帧末失活 | 未续期的区域（`frameStamp` 停在旧帧）自动 `active=false` |

**认知统一**：主界面页面与悬浮窗都走 RegionSystem，不存在第二套滚动实现。页面没有滚动条只是因为内容没超高，不是机制不同。

### 2.2 WindowManager 输入路由

所有输入由系统统一路由，业务代码不自己检测鼠标/键盘：

| 输入 | 系统派发目标 |
|------|-------------|
| 鼠标按下 | 悬浮球(最高优先) → 面板命中测试 → 点击外部关闭 → 遮罩屏障 → 标题栏按钮 → 系统滚动条 → 内容点击(handler.click) |
| 鼠标移动 | 拖拽移动(MODE_MOVE) → 缩放拖拽(MODE_RESIZE) → 滚动条拖拽(MODE_SCROLLBAR) → 悬浮球拖拽(MODE_BALL) → 内容拖拽(handler.drag) |
| 鼠标释放 | 悬浮球吸附/唤醒/恢复 → 内容释放(handler.release) |
| 滚轮 | handler滚轮优先 → 区域系统滚轮 → 遮罩吸收/穿透 |
| 键盘热键 | **KeyRouter 键路由**（见下）——禁止散写 |

### 2.2.1 键路由 KeyRouter（热键唯一实现，已收编）

> 详细规则见《热键系统规范.md》。历史教训先行：热键曾散写三处（页面各抄一份 /
> 搬到应用帧全局判定），后又全删，最终收编为 KeyRouter——**两步都不白走：先删干净
> 散写实现，再建系统**。第一版做成「内容页表 + 全局表」两档仍不够：「限制 3 底」
> 靠 3 页各抄一份就退化成散写，故收敛为**一张注册表 + 作用域字段**。

- **判定链**：文本输入有焦点 → 整链让位；统一注册表按序匹配「键 + 修饰 + 作用域」→ 未命中即丢弃，**没有隐式全局兜底**
- **声明方式**：`AppWindow::buildKeyBindings()` 一行一条 `{键码, 修饰, 动作, scope, contents, reason}`；动作返回 `bool`（false = 这次不接，继续找下一条）
- **作用域三档（同一字段）**：A 全局 `KSCOPE_ALL`（+必填 reason）/ B 指定 1 底 `KSCOPE_ONLY, {"game"}` / C 限制 N 底 `KSCOPE_ONLY, {"start","game","base"}`；系统拿当前内容页名比对白名单，换页自动换作用域
- **审计**：建表时 `KeyRouter::audit()` 逐条打印 A/B/C 档与白名单；全局缺理由、限定档白名单为空即告警
- **页面侧**：不再持有键表，只提供动作/状态接口（如 `savesPageOpen()` / `closeSavesPage()`）
- **红线**：页面/处理器里出现 `if (in.keyPressed(...))` 散写热键即违规（只允许 Input / KeyRouter / TextInputSystem 三处）；0-9 开窗等隐式键位已废除，开窗走按钮墙等界面入口

### 2.3 LayerStack 分层渲染

物理序 = 栈序（zOrder 已废除）。默认四层自底向上：

```
SCENE   — 场景内容
PLAYER  — 播放器相关
DEV     — 开发调试（默认最上层交互）
GLOBAL  — 全局置顶
```

单窗渲染管线（系统自动执行）：
```
全屏遮罩 → 系统chrome(阴影/底板/标题栏) → handler内容 → 滚动条 → 标题栏按钮 → 缩放手柄
```

业务可用 `setupLayers()` 提供自定义层序，引擎代码不含固定层数假设。

### 2.4 帧时序（WindowManager::frame）

每帧由系统自动执行，业务代码不参与时序控制：

```
0. setAAEnabled      — SDF AA 总开关
1. updateFade         — 淡入淡出推进（dt驱动）
2. openPending        — 待打开队列统一创建
3. PollColorPicker    — 颜色选择器目标注入
4. renderAll          — 分层渲染（chrome+内容+滚动条+按钮）
5. renderBalls        — 悬浮球最后画
6. endFrame           — 区域系统收帧（未续期失活+clamp）
7. flushDisposed      — 物理回收淡出完成的窗口
```

---

## 3. 配置表驱动

### 3.1 核心原则

**配置表描述"有什么"，系统负责"怎么运转"，扩展代码只写"画什么"。**

引擎升级只改系统代码；业务扩展只加表项和处理器。两条线永不相交。

### 3.2 WindowConfig

静态表（`WINDOW_CONFIGS[]` 编译期数组）+ 动态注册（`RegisterWindowConfig()` deque存储）。

关键字段：`name`/`title`/`defaultSize`/`layer`/`flags`(21位)/`handler`/`closePolicy`/`cornerRadii`/`overlayAlpha`

禁止任何 `if(config->id == "xxx")` 式分支。

### 3.3 PageConfig

`PAGE_CONFIGS[]` 静态表，字段：`id`/`title`/`icon`/`desc`/`handlerName`

### 3.4 ThemeData

35套主题 × 50+颜色字段，JSON持久化。任何新UI颜色必须先进 ThemeColors 再引用。

### 3.5 UiContext 派生公式

视觉参数全引擎唯一计算点：

| 派生参数 | 公式 |
|----------|------|
| `borderWidth()` | `1.0f * thicknessUser * scale` |
| `shadowBlur()` | `2.0f`（多层叠层阴影层数） |
| `shadowAlpha()` | `(30.0f/255.0f) * shadowStrength` |
| `radiusScale()` | `radiusScaleUser` |

系统chrome（底板/标题栏/阴影）只从 UiContext 读取——单源计算，任何窗口模块禁止自存这些参数。

---

## 4. 多应用窗口架构

### 4.1 结构

```
AppManager（全局单例，main.cpp 持有）
 ├─ AppWindow 主窗口（必须存在，销毁即退出）
 │   ├─ Platform::Window（GLFW 窗口 + GL/VK 上下文）
 │   ├─ WindowManager（本应用私有悬浮窗表）
 │   ├─ LayerStack（本应用私有分层栈）
 │   ├─ RegionSystem（本应用私有区域系统）
 │   ├─ UiContext（本应用私有全局参数）
 │   └─ AppContentHandler 主界面（页面化）
 └─ AppWindow 子窗口（可选，多个）
     └─ 同上结构，内容由 AppContentHandler 按名分发
```

每个应用拥有一整套独立栈。不存在全局单例。

### 4.2 AppFwd 转发宏

旧全局名通过宏转发到当前应用：

| 旧全局名 | 转发到 |
|----------|--------|
| `g_uiCtx` | 当前应用的 UiContext |
| `g_layerStack` | 当前应用的 LayerStack |
| `g_winMgr` | 当前应用的 WindowManager |
| `g_regions` | 当前应用的 RegionSystem |

语义："当前正在被处理的那个应用"。新代码可直接用这些宏，但要知道它们是"当前应用"而非"全局"。

### 4.3 生命周期

- `createApp()` 创建，`destroyApp()` 销毁
- 父关子关：销毁父窗口级联销毁全部子窗口
- 子窗口可配置"禁悬浮窗"（不创建 WindowManager/LayerStack/RegionSystem）
- 帧末统一处理 `pendingOpen`（延迟开窗）与 `flushDisposed`（延迟销毁）
- 处理器内不得当场增删窗口

### 4.4 AppSnapshot 快照迁移

F2 切换渲染后端、renderRes 改变真实分辨率档位时：
1. 旧窗口序列化关键状态到 `AppSnapshot`（悬浮窗开关集、主题、层级序等）
2. 销毁旧 GLFW 窗口，按新后端/新分辨率重建
3. 新窗口从快照恢复

扩展新窗口时，若其开关状态需要跨 F2 存活，必须实现快照字段。

---

## 5. 渲染架构

### 5.1 双后端

- `RenderDevice` 纯虚接口定义后端能力
- GL 后端：OpenGL 3.3 core，MSAA 离屏 FBO，blit 到默认帧缓冲
- VK 后端：Vulkan 1.3，离屏 image 渲染后 blit 到 swapchain
- F2 热切换走 AppSnapshot 流程

### 5.2 真实分辨率降档

窗口逻辑坐标不变，离屏缓冲按 `renderRes` 档位缩小渲染，再 blit 放大到实际窗口。低配机器降档保帧率，UI布局零感知。

### 5.3 RenderThread 线程模式

四种模式：单线程 / 双线程 / 四线程 / 全部线程。主循环按模式把帧任务派发给渲染线程，`pause/resume` 协议保证切换安全。业务代码不感知线程数。

### 5.4 FramePacket 帧命令流

每帧绘制命令录制成 `FramePacket`。支持回放（同一 packet 在 GL/VK 任意后端重放，结果逐位一致）和录制文件（性能问题可脱机回放定位）。这是"双后端行为一致"的机器验证手段。

---

## 6. 资源与IO

### 6.1 UTF-8 单源

`Assets::assetPath()` 把相对资源名解析为资源根下的绝对路径；读写文件统一走 `Assets`（内部 `_wfopen` 宽字符打开，路径仍传 UTF-8 char*）。Windows 中文用户名路径正常工作。禁止业务代码直接 `fopen`/`ifstream`。

### 6.2 字体

stb_truetype 三档烘焙（normal/big/small），assetPath 解析 ttf。renderScale 变化即时补偿字形尺寸，跨阈值去抖触发重烘焙。文本输入/光标定位全链 UTF-8（caretByte 字节定位，非字符数）。

### 6.3 输入与事件

- GLFW 回调按 `userPointer` 分流到对应 AppWindow 的私有事件队列
- 需要跨帧记忆的交互用窗口 id/元素 id 驱动（deque 迭代器会失效）
- 全局热键是位集（`HOTKEY_*` 枚举），`UiContext::hotkeyMask` 集中管理
- 文件拖放：`onDrop` → 存入窗口私有队列 → `takeDroppedFiles()` 取出即清
- `frameId` 每帧自增，需要"每帧一次"语义的地方用它

---

## 7. 扩展指南

### 速查表

| 我要新增… | 只需做 | 禁止做 |
|-----------|--------|--------|
| 悬浮窗 | WinHandlers 声明+实现 / WindowConfig 加行或动态注册 / `open()` | 改 WindowManager/LayerStack/RegionSystem |
| 下拉选择 | `g_dropdowns.draw` 声明 + `renderPopups` + 交互三函数 + `target`/`dirty` 写值 | 自画下拉按钮/自管展开状态/自写裁剪滚动/自画滚动条 |
| 主界面页面 | PageConfig 加行 + PageHandler 六回调 | 改 MainUI 框架代码 |
| 自定义层级 | `setupLayers()` 提供层序 | 改引擎默认四层或固定层数假设 |
| 子窗口内容 | AppContentHandler 注册 handler 名 | 改分发器 |
| 主题色 | ThemeColors 加字段 + 各主题 JSON 补值 | 写局部常量色 |
| 热键 | HOTKEY_* 加位 + 一处响应 | 裸 `glfwGetKey` 散查 |
| 绘制原语 | RenderDevice 接口 + GL/VK 各实现 + wctl 包装 | 在业务代码里摸 GL/VK 原生 API |

每行右侧都不出现"改 WindowManager / 改 LayerStack / 改 RegionSystem"——如果出现了，说明系统缺能力，应该先补系统而不是改表。

### 新增悬浮窗完整步骤

1. `WinHandlers.h` 声明处理器（八个回调按需实现，空缺可不写）
2. `WinHandlers_*.cpp` 实现处理器，用 `getState<T>()` 挂私有状态
3. 静态窗口：`WindowConfig` 表加一行；动态窗口：启动时 `RegisterWindowConfig()`
4. 打开：`WindowManager::open(name)`；关闭走统一关闭按钮
5. 若需跨 F2 存活，在快照序列化里加开关位
6. 完毕。不改系统任何文件

### 新增主界面页面完整步骤

1. `PageConfig` 表加一行（id/title/icon/desc/handlerName）
2. 实现 `PageHandler` 六回调（按需实现空缺不调用）
3. `RegisterAllPageHandlers()` 中注册
4. 完毕。不改 MainUI 框架代码

### 新增绘制原语完整步骤

1. `RenderDevice.h` 接口加纯虚方法
2. `GLDevice.h` 实现一次（OpenGL 3.3）
3. `VKDevice.h` 实现一次（Vulkan 1.3）
4. `WinControls.h`（wctl）或 `PageControls.h`（pctl）加包装函数
5. 完毕。业务代码通过 wctl/pctl 调用，不直接调 RenderDevice

### 共享控件库

- **wctl**（窗口控件）：drawBtn/drawBtnSecondary/drawProgress/drawInput/drawCheck/drawToggleOn/drawSlider
- **pctl**（页面控件）：drawTabItem/drawSideItem/drawSegItem/drawInputBox/drawStepper/drawFocusGlow/drawGradientArc/drawCircularProgress/drawProgressBar/drawToggle/drawSliderFull
- **wbtn**（统一按钮）：三态（常态/悬停/按下）+ 命中测试 + 动作执行，扩展代码不得自画按钮边框、自测命中

### RegionSystem 使用模式

悬浮窗处理器中：
```cpp
RegionHandle h = g_regions.begin(dev, win, req);
  // 在 h 内绘制（坐标可超出区域，系统自动裁剪；纵向用 h.scrollY 平移）
g_regions.end(dev, h, contentH);
```

页面处理器中：
```cpp
RegionHandle h = g_regions.begin(dev, vwin(), {相对 content 原点, ...});
  // 绘制（坐标可超出，系统自动裁剪）
g_regions.end(dev, h, contentH);   // 超出视口 → 系统自动生成滚动容器
```

---

## 8. 历史问题

### 已废除的旧设计

| 旧设计 | 问题 | 现状 |
|--------|------|------|
| GDI+/BitBlt 绘制 | 性能差、无法跨平台 | GL 3.3 / VK 1.3 双后端 + RenderDevice 抽象 |
| wchar_t / L"..." 全宽字符 | 编码混乱、跨平台困难 | UTF-8 char 全链 + Assets 宽字符打开 |
| zOrder 数值 + 算术平均插入 | 复杂、不可预测 | 物理序=栈序，zOrder 已废除 |
| 单应用全局单例 g_layerStack | 无法多窗口 | 多应用，每 AppWindow 独立栈，AppFwd 转发 |
| BASE/GAME_UI/OVERLAY/GLOBAL 四层 | 命名混乱 | SCENE/PLAYER/DEV/GLOBAL + setupLayers 自定义 |
| 固定 60fps 假设 | 帧率波动影响动画 | steady_clock 真实 dt，钳制 0~0.1s |
| 单线程渲染 | 无法利用多核 | RenderThread 四模式 |
| Element.h 自带 ScrollState/drawScrollbar | 硬编码灰色、零调用者、死代码 | 整体删除，滚动认知唯一走 RegionSystem |

### 遗留清理实例

| 问题 | 说明 |
|------|------|
| thicknessLevel 幽灵参数 | 删了绘制但没删字段，残留半套 |
| 主题工作室"脚本"占位 tab | 功能不存在但 UI 入口残留 |
| 底栏无效"取消"按钮 | 按钮存在但无实际行为 |

教训：删功能必须删干净（参数、字段、UI行、文案、常量同批消失），残留半套 = 下一个会话的排查成本。

### 验证清单（UI引擎专属）

1. `cmake --build build`（Release，配置 `-DCMAKE_BUILD_TYPE=Release`）零错误零警告
2. `cmake --build build-debug`（Debug，配置 `-DCMAKE_BUILD_TYPE=Debug`）同上
3. 启动冒烟：主界面正常、fps 数量级正常、shot 截图正常
4. F2 切后端：窗口状态经快照迁移无丢失
5. 滚轮交互：所有滚动区长走系统滚动条，无自绘
6. 中文路径用户名机器上资源加载正常（Assets UTF-8 链路）
7. 若改了后端绘制：FramePacket 录帧，GL/VK 双后端回放逐位一致
8. 删除类改动：全局搜索被删符号，确认零残留