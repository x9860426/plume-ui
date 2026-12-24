# Plume-UI+ · AI 导航（先读这一页，别盲猜）

> 本文件 = 项目内导航（给 AI / 新人用）：**要干什么 → 先读哪个文件 → 读到再动手**。
> 真正的规范全文在平台：`D:\0-工作规范\AI共用记忆平台\自动读规范.md`（入口，按路由读必读 7 篇 + 项目分片）。
> 本页只做导航，不替代规范、不抄签名；动手前一律打开目标头文件读真实声明（`文件:行` + 完整签名）。

## 0. 三份总账（改代码前先看）

| 想知道 | 看 |
|---|---|
| 引擎已有什么 / 唯一实现在哪 | `引擎模块清单.md`（项目根，必读） |
| 系统派发点总表 / 禁止自写什么 | `系统派发清单.md`（项目根） |
| Screen 骨架硬规则（Space / 状态归属 / 行数 / 禁裸 new） | `UI骨架规范.md`（项目根） |
| 引擎版本 / 升版规则 | `引擎版本.md`；代码唯一源 `src/core/Version.h` |
| 编译 / 验证命令细节 | `扩展指南.md`、`verify.ps1` |
| 平台规范分片（按需） | `D:\0-工作规范\AI共用记忆平台\规范\按需\项目\Plume-UI\`（`00-索引.md` 分片导航） |

## 1. 目录地图（`src/`）

| 目录 | 放什么 |
|---|---|
| `src/app/` | 应用窗口生命周期 `AppWindow.*`（frame 帧序、内容切换、`createEmbedded` 嵌入子窗）、内容注册表 `AppContent.*`、`AppManager` |
| `src/core/` | 基础：`Input.*` / `Event.h`、`Log.h`、`Assets.*`、`Font*` 底层、`Ticker.*`、`Version.h` |
| `src/platform/` | 平台层：`Window.*`（Win/Android 各一份）、`IFileSystem` |
| `src/render/` | `RenderDevice.h` 抽象；`gl/GLDevice*`、`vk/VKDevice*` 双后端；录制/回放 |
| `src/ui/` | 页面内容：`MainPreview.*`（main 底页）、`Theme.*`、`Element.*`、`TextTag.*`、`Units.h` |
| `src/ui/screen/` | Screen 骨架：`Screen.h`（Screen/Area/Strip/Space）、`ScreenSystem`（输入/渲染）、`ScreenLayout`（拆分布局/存读）、`ScreenShare`（实例引用计数/共享模式）、`ScreenUndo`、`Space*.cpp`（Space 实现）、`ScreenDemo` / `ScreenImeTest` |
| `src/ui/win/` | 窗口系统：`WindowManager`（输入路由/拖窗/开窗）、`LayerStack`（分层/淡入/布局）、`WindowConfig`（配置表+flags）、`WindowInstance`、`HandlerRegistry`、`WinHandlers_*.cpp`（各悬浮窗处理器）、`RegionSystem`（滚动/裁剪）、`TextInputSystem`、`KeyRouter`、`WindowButtons`、`WinControls*`（控件库）、`UiContext.h`（参数单源） |
| `src/ui/focus/` `tip/` `undo/` `i18n/` `diag/` | 焦点链 / tooltip+光标 / undo 栈 / 多语言 / 违规自检 |
| `tests/` `tools/` | `ui_core_test.cpp`；`tools/texttag_test.cpp`、`tools/ticker_test.cpp`、`tools/check_rules.ps1`（+白名单） |
| `assets/` `themes/` `res/` | 资源 / 主题 JSON / 图标等 |
| `deps/` `extlib/` | 第三方源码（glfw / freetype / lua / doctest / nlohmann / glad / stb / cgltf） |
| `0-Release/` | 构建目录（MinGW Makefiles / Release，可复现产物，不入库） |
| `修改记录/` | 每次改动的流水 `YYYY-MM-DD-HHMM-一句话.txt`（默认不读，追溯才看） |

## 2. 改什么 → 先读哪（常用落点速查）

| 你要干什么 | 唯一入口（先读这个） | 关键符号 / 备注 |
|---|---|---|
| 加 / 改一个底页（AppContent） | `src/app/AppContent.h` `AppContentHandler`；实现看 `ui/MainPreview.cpp`（main）、`ui/screen/ScreenDemo.cpp`、`ui/screen/ScreenImeTest.cpp` | 注册表 `registerAppContent`；`registerBuiltinAppContents()` 加一行；内容态挂 `app->contentData()` |
| 底页 Space（`app.<底页名>`，Area 里跑一份独立底页） | `src/ui/screen/SpaceAppContent.cpp`；声明 `BuiltinSpaces.h` | `appContentSpaceId()` / `registerAppContentSpaces()`；每区独立 `SpaceType.shared=false`；`SpaceType::tick` 每帧把宿主输入转本地坐标 |
| 共享窗 Space（悬浮窗内容挂进 Area） | `src/ui/screen/SpaceSharedWin.cpp` + `ui/win/WindowConfig.h` | 窗配置加 `WIN_SHARED` → 自动登记 `win.<配置id>`（现在 `debug_settings` → `win.debug_settings`） |
| Screen 骨架（Area/拆分/布局/存读） | `src/ui/screen/Screen.h`；实现 `ScreenLayout.cpp` `ScreenSystem.cpp` `ScreenShare.cpp` `ScreenUndo.cpp` | `addArea/splitArea/setSplitRatio/mergeArea/maximizeArea/layoutScreen/screenUpdate/screenRender/screenPointerEvent` |
| 新增一个 Space（区域内容类型） | `src/ui/screen/SpaceRegistry.h` `SpaceType` + `SpaceRegistry.cpp`；样板 `SpaceAppContent.cpp` / `SpaceSharedWin.cpp` | 新文件定义回调 + `registerBuiltinSpaces()` 加注册；`SpaceType` 字段只末尾追加；禁 `if (id=="")` |
| 应用窗口 / 帧循环 / 内容切换 | `src/app/AppWindow.h` `.cpp` | `frame()` 帧序、`createApp`、`requestContentSwitch`；嵌入子窗 `createEmbedded/destroyEmbedded/setEmbeddedSize` |
| 悬浮窗层 / 输入路由 / 拖窗 | `src/ui/win/WindowManager.h` `.cpp`、`LayerStack.h` `.cpp`、`WindowInstance.h` | 命中唯一消费、pendingOpen、`applyWindowMove`、`openWindow` |
| 悬浮窗配置表 / 新增窗 | `src/ui/win/WindowConfig.h`（`WINDOW_CONFIGS` / `WindowFlags`）、`HandlerRegistry.h`、`WinHandlers_*.cpp` | 加配置行 + 写 handler + 注册 |
| 全局参数（缩放/尺寸/AA/DPI/安全区…） | `src/ui/win/UiContext.h`（`UiContext` 全部字段 + 派生公式） | 参数从 `g_uiCtx` 取，禁裸值；新字段**只末尾追加**（例：`clampWindows`） |
| 输入事件 | `src/core/Input.h` `.cpp`、`src/core/Event.h` | `Input::mousePressed/mouseReleased/mouseDown/wheelDelta/chars`；`EventKind` |
| 滚动 / 裁剪 / 滚动条 | `src/ui/win/RegionSystem.h` `.cpp` | 只填 `RegionRequest`；禁自写 `pushScissorRect` / 自画滚动条 / 裸 clamp |
| 文本输入 / IME | `src/ui/win/TextInputSystem.h` `.cpp`、`WinControls_Input.cpp`（`drawInput`） | 焦点 `requestFocus/blurAll`，字符流 `feedChars` |
| 渲染抽象 / 后端 | `src/render/RenderDevice.h`；`render/gl/GLDevice*.cpp`、`render/vk/VKDevice*.cpp` | 只走 `RenderDevice` 接口；平移三件套 `setVertexProjector` + `setPageTransform` + `setScissorOffset`（用完复位） |
| 字体 / 图片 / 主题 / 控件 | `ui/Font.h` `.cpp`、`ui/win/ImageSystem.h`、`ui/Theme.h`、`ui/win/WinControls.h`（`wctl`） | 主题令牌 `currentColors()`；`g_images.load/draw` |
| 热键 | `ui/win/KeyRouter.h` + `ui/win/UiHotkeys.cpp` | 表里加 `bind({key,mods,act,scope,contents,reason})`；页面禁 `in.keyPressed(...)` 散写 |
| 焦点链 / tooltip / undo / i18n | `ui/focus/FocusManager.h`、`ui/tip/TipSystem.h`、`ui/undo/UndoStack.h`、`ui/i18n/I18n.h` | 按各自头文件 API 调用，别另写第二套 |
| 违规自检 | `ui/diag/ViolationSystem.h`、`tools/check_rules.ps1`、`check_rules_whitelist.txt` | `UI_VIOLATION("CODE", u8"…")`；白名单必须写理由 |

## 3. 构建 / 运行 / 测试（照抄能跑）

```powershell
# 构建（Release，MinGW Makefiles，自动带 check_rules 前置）
cmake --build 'F:\0-Plume-UI\Plume-UI+\0-Release' -j 8

# 运行（0-Release 目录下）
Set-Location 'F:\0-Plume-UI\Plume-UI+\0-Release'
.\Plume-UI.exe                          # 默认 main 底页
.\Plume-UI.exe --content screen_demo    # 3 区演示页（app.main | app.ime_test | win.debug_settings）
.\Plume-UI.exe --content ime_test       # IME 中文输入测试页
.\Plume-UI.exe --open debug_settings    # 直接开调试设置窗（F2 同款）
.\Plume-UI.exe --vk                     # Vulkan 后端（默认 OpenGL）

# 单测
.\tests\ui_core_test.exe                # 5 用例 / 42 断言
.\tests\texttag_test.exe                # 44 断言
.\tests\ticker_test.exe                 # 节拍器打印型自测

# 规范自检
pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\0-Plume-UI\Plume-UI+\tools\check_rules.ps1'
pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\0-Plume-UI\Plume-UI+\tools\check_rules.ps1' -SelfTest
```

常用命令行参数（完整见 `src/UiMain.cpp` 的 parse 段）：`--content <main|screen_demo|ime_test>`、`--open <窗配置id>`、`--vk|--gl`、`--apps N`（多窗口）、`--threads N`、`--winsize W H`、`--screenshared`、`--screensplit <秒>`、`--orbopen`、`--shot <tag>`、`--hidebar`、`--fsafter <秒>`。
注意：根目录 `verify.ps1` 是沙盒时代旧检查（已知基线 FAIL，见 `引擎模块清单.md` 末行）；以单测 + 冒烟为准。

## 4. 名词表（本项目黑话）

| 词 | 意思 |
|---|---|
| 底 / 底页 | `AppContent` 的一页：`main`（主界面）、`screen_demo`、`ime_test` |
| Screen / Area / Strip | 一页布局 / 一个矩形区域 / 区域条带（header 等） |
| Space / SpaceType | 区域渲染内容契约 + 注册表（`SpaceRegistry.h`），`id` 查表派发 |
| SpaceInstance | Space 实例（引用计数；共享标记 `SpaceType.shared=true` 时同类型宿主共用一份） |
| 共享窗 Space | id=`win.<窗配置id>`（`WindowConfig` 标 `WIN_SHARED` 自动登记，如 `win.debug_settings`） |
| 底页 Space / 模拟底 | id=`app.<底页名>`（`app.main` / `app.ime_test` / `app.screen_demo`），Area 里跑一份独立 AppContent |
| 嵌入子窗 | `AppWindow::createEmbedded()` 造的轻量 AppWindow（无平台窗口/设备/字体）——每区一份 |
| 悬浮窗层 | `LayerStack` + `WindowManager`：命中唯一消费、层序、拖拽、淡入淡出 |
| 共享模式 `sharedMode` / 共享宿主 | `ScreenShare.cpp` 的共享实例表（`registerSharedHost` / `bindShared`） |
| `UI_VIOLATION` | 运行期违规自检（红条 + F2 违规页） |

## 5. 硬约定（踩了 check_rules 或评审会炸）

1. **表驱动**：Space 走 `SpaceType` 注册表、悬浮窗走 `WindowConfig` 表；禁 `if (id == "...")` 分派。
2. **参数单源**：缩放/尺寸/AA/DPI/安全区…全在 `UiContext`（`g_uiCtx`）；禁裸值、禁 double-scale（`pageScale`/`uiScaleEff` 单源）。
3. **状态归属**：窗口私有 → `win.getState<T>()`；Area 私有 → `SpaceType::init` 返回的 state；跨窗服务 → 显式 service 白名单；禁新增 static 全局可变。
4. **渲染平移三件套**：`setVertexProjector`（顶点）+ `setPageTransform`（SDF 页面逆单应）+ `setScissorOffset`（裁剪矩形）；作用域用完必须复位。
5. **嵌入子窗**：子窗只在 `SpaceType::tick`（非渲染期）里懒建（渲染期 `screenSetRendering` 护栏会拒）；`ctx.clampWindows=false` 表「虚拟屏不是边界限制」；底页里 `openWindow` 直接开宿主层（`appEmbeddedOpenWindow`）。
6. **改 WindowManager / LayerStack 之前**：先想能不能参数化（走 `UiContext` 字段 / 注入接口），别写「是否嵌入」这类业务特判；确需扩展在 `系统派发清单.md` 写理由。
7. **禁裸 new/delete**（`src/ui/screen/` 系统实现内部除外，且要白名单 + 理由）；**文件 ≤ 1000 行**（`src/ui/**`）。
8. **改完必做**：Release 0 error 0 warning → `check_rules` PASS → 单测 → 冒烟 → 写 `修改记录\YYYY-MM-DD-HHMM-一句话.txt`；未肉眼验收要写明；未编 Debug 要写明；不 commit 不 push（除非用户说）。

## 6. 不盲猜流程（AI 照着做）

1. **查表**：要动的符号在本页 §2 / `引擎模块清单.md` / `系统派发清单.md` 找落点；
2. **读声明**：打开落点头文件，读到 `文件:行` + 完整签名（参数、返回、默认值）再动手；
3. **判定**：命中已有实现 → 只调用/扩展那一处；未命中 → 新建且只建一份，回填清单；
4. **收尾**：`grep` 查残留 → 构建 → check_rules → 单测 → 冒烟 → 修改记录 → 交付贴 `文件:行` + 签名。