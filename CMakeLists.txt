cmake_minimum_required(VERSION 3.16)
project(plume_ui LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/Zc:char8_t-> /utf-8)
else()
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-char8_t>)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-aggressive-loop-optimizations>)
endif()

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(DEPS "${CMAKE_CURRENT_SOURCE_DIR}/deps")
set(VCPKG_ROOT "${DEPS}/vcpkg_installed/x64-windows")
list(PREPEND CMAKE_PREFIX_PATH "${VCPKG_ROOT}")
link_directories("${VCPKG_ROOT}/lib")

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${DEPS}/glfw-src" "${CMAKE_BINARY_DIR}/glfw-build" EXCLUDE_FROM_ALL)

if(DEFINED ENV{VULKAN_SDK})
    file(TO_CMAKE_PATH "$ENV{VULKAN_SDK}" _wx_vulkan_sdk)
    if(EXISTS "${_wx_vulkan_sdk}/Include/vulkan/vk_platform.h")
        set(Vulkan_INCLUDE_DIR "${_wx_vulkan_sdk}/Include" CACHE PATH "Vulkan SDK headers" FORCE)
        set(Vulkan_LIBRARY "${_wx_vulkan_sdk}/Lib/vulkan-1.lib" CACHE FILEPATH "Vulkan SDK import library" FORCE)
    endif()
endif()
find_package(OpenGL REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Vulkan QUIET)

add_library(glad_gl_core STATIC "${DEPS}/glad/src/gl.c")
target_include_directories(glad_gl_core PUBLIC "${DEPS}/glad/include")

file(GLOB LUA_SOURCES "${DEPS}/lua-5.4/*.c")
list(REMOVE_ITEM LUA_SOURCES
    "${DEPS}/lua-5.4/lua.c"
    "${DEPS}/lua-5.4/luac.c"
    "${DEPS}/lua-5.4/onelua.c")
add_library(lua54 STATIC ${LUA_SOURCES})
target_include_directories(lua54 PUBLIC "${DEPS}/lua-5.4")
if(WIN32)
    target_compile_definitions(lua54 PRIVATE LUA_USE_WINDOWS)
else()
    target_compile_definitions(lua54 PRIVATE LUA_USE_POSIX)
endif()

add_library(tinyxml2 STATIC "${DEPS}/tinyxml2/tinyxml2.cpp")
target_include_directories(tinyxml2 PUBLIC "${DEPS}/tinyxml2")

# P0-A 换成熟生态：FreeType 2.13.3（字体光栅，FTL/BSD；deps/freetype-src 源码静态编译进 ui_engine）
# 只开内置 CFF/TTF/SFNT 驱动：关 zlib/bzip2/png/harfbuzz/brotli 外部依赖（字体文件已是本地内存，不走压缩包/网络）
set(FT_DISABLE_ZLIB TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI TRUE CACHE BOOL "" FORCE)
set(FT_ENABLE_ERROR_STRINGS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${DEPS}/freetype-src" "${CMAKE_BINARY_DIR}/freetype-build" EXCLUDE_FROM_ALL)
if(TARGET freetype)
    target_compile_options(freetype PRIVATE -w)   # 第三方库静默其自身警告（本工程警告计数口径不变）
endif()

set(UI_ENGINE_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${SRC}"
    "${SRC}/core"
    "${SRC}/platform"
    "${SRC}/platform/iface"
    "${SRC}/game"
    "${DEPS}/stb-src"
    "${DEPS}/stb"
    "${DEPS}/cgltf"
    "${DEPS}/nlohmann_json-src/single_include"
    "${DEPS}/glad/include"
    "${DEPS}/tinyxml2"
    "${DEPS}/freetype-src/include"
    "${CMAKE_BINARY_DIR}/freetype-build/include"
    "${VCPKG_ROOT}/include")

file(GLOB_RECURSE UI_ENGINE_CORE_SOURCES CONFIGURE_DEPENDS
    "${SRC}/core/*.cpp"
    "${SRC}/platform/*.cpp"
    "${SRC}/render/*.cpp")
file(GLOB UI_ENGINE_UI_SOURCES CONFIGURE_DEPENDS
    "${SRC}/ui/*.cpp"
    "${SRC}/ui/page/*.cpp"
    "${SRC}/ui/account/*.cpp"
    "${SRC}/ui/screen/*.cpp"    # Screen 骨架（系统层：Screen/Area/Strip/Space 注册表 + 内置 Space）
    "${SRC}/ui/focus/*.cpp"     # P3.1 统一焦点管理器（系统层：控件级焦点遍历 + 跨悬浮窗 + 焦点环）
    "${SRC}/ui/tip/*.cpp"       # P3.3 统一 tooltip + 光标形状（系统层；新增系统目录 glob 行·单列理由：TipSystem 进程唯一 service）
    "${SRC}/ui/undo/*.cpp"      # P3.4 统一 undo/redo 命令栈（系统层；单列理由：UndoStack svc 进程唯一）
    "${SRC}/ui/i18n/*.cpp"      # P3.5 多语言文案表（系统层；单列理由：I18n 进程唯一当前语言 service）
    "${SRC}/ui/diag/*.cpp")     # 运行期违规自检系统 ViolationSystem（系统层；单列理由：进程唯一违规记录 service）

# Android 平台层（src/platform/android/*）不进桌面构建：它 include <android/native_window.h>、<EGL/egl.h>。
# 桌面与安卓共用同一份 src/，平台实现按目录分开，各自构建脚本只挑自己那一份：
#   Windows → src/platform/win/*       （GLOB_RECURSE 会自动带上）
#   Android → src/platform/android/*   （android/app/src/main/cpp/CMakeLists.txt 里挑）
if(NOT ANDROID)
    list(FILTER UI_ENGINE_CORE_SOURCES EXCLUDE REGEX "/platform/android/")
endif()

set(UI_ENGINE_WIN_SYSTEM_SOURCES
    "${SRC}/ui/win/WindowManager.cpp"
    "${SRC}/ui/win/LayerStack.cpp"
    "${SRC}/ui/win/LayerStack_Layout.cpp"
    "${SRC}/ui/win/RegionSystem.cpp"
    "${SRC}/ui/win/DropdownSystem.cpp"
    "${SRC}/ui/win/SplitterSystem.cpp"
    "${SRC}/ui/win/SliderSystem.cpp"
    "${SRC}/ui/win/TextInputSystem.cpp"
    "${SRC}/ui/win/SandboxSystem.cpp"
    "${SRC}/ui/win/TouchSystem.cpp"

    "${SRC}/ui/win/WindowButtons.cpp"
    "${SRC}/ui/win/KeyRouter.cpp"
    "${SRC}/ui/win/LayerGraphSystem.cpp"
    "${SRC}/ui/win/ImageSystem.cpp"
    "${SRC}/ui/win/UiDialog.cpp"
    "${SRC}/ui/win/CtxMenu.cpp"
    "${SRC}/ui/win/ControlDraw.cpp"
    "${SRC}/ui/win/ControlDraw_Bodies.cpp"
    "${SRC}/ui/win/CtlParams.cpp"
    "${SRC}/ui/win/ScrollContainerCanvas.cpp"
    "${SRC}/ui/win/SoloSandboxCanvas.cpp"
    "${SRC}/ui/win/UiKernelApi.cpp"
    "${SRC}/ui/win/WinControls.cpp"
    "${SRC}/ui/win/WinControls_Btn.cpp"
    "${SRC}/ui/win/WinControls_Input.cpp"
    "${SRC}/ui/win/WinControls_Misc.cpp"
    "${SRC}/ui/win/WinControls_Progress.cpp"
    "${SRC}/ui/win/WinControls_Slider.cpp"
    "${SRC}/ui/win/WinControls_Text.cpp"
    "${SRC}/ui/win/WinControls_Toggle.cpp")

add_library(ui_engine STATIC ${UI_ENGINE_CORE_SOURCES} ${UI_ENGINE_UI_SOURCES} ${UI_ENGINE_WIN_SYSTEM_SOURCES})
set_target_properties(ui_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ui_engine PUBLIC ${UI_ENGINE_INCLUDE_DIRS})
target_compile_definitions(ui_engine PUBLIC GLM_FORCE_DOUBLE)

if(Vulkan_INCLUDE_DIR AND EXISTS "${Vulkan_INCLUDE_DIR}/vulkan/vulkan_core.h")
    target_compile_definitions(ui_engine PUBLIC UIENGINE_HAS_VULKAN=1)
    target_include_directories(ui_engine BEFORE PUBLIC "${Vulkan_INCLUDE_DIR}")
else()
    target_compile_definitions(ui_engine PUBLIC UIENGINE_HAS_VULKAN=0)
endif()
if(Vulkan_LIBRARY)
    target_link_libraries(ui_engine PUBLIC "${Vulkan_LIBRARY}")
endif()

if(WIN32)
    set(WX_PLATFORM_LIBS
        opengl32 winmm windowscodecs ole32
        gdi32 user32 shell32 advapi32 comdlg32 oleaut32 uuid winspool
        imm32)
    set(WX_PLATFORM_LINK_OPTIONS -static -static-libgcc -static-libstdc++)
else()
    set(WX_PLATFORM_LIBS "")
    set(WX_PLATFORM_LINK_OPTIONS "")
endif()

if(TARGET freetype)
    target_link_libraries(ui_engine PUBLIC freetype)   # P0-A：Font.cpp 字体光栅走 FreeType（静态库）
endif()
target_link_libraries(ui_engine PUBLIC
    glad_gl_core lua54 tinyxml2 glfw OpenGL::GL z ${WX_PLATFORM_LIBS})

file(GLOB_RECURSE BUSINESS_APP_SOURCES CONFIGURE_DEPENDS
    "${SRC}/app/*.cpp"
    "${SRC}/game/*.cpp")

file(GLOB BUSINESS_WIN_SOURCES CONFIGURE_DEPENDS
    "${SRC}/ui/win/*.cpp")

list(REMOVE_ITEM BUSINESS_WIN_SOURCES ${UI_ENGINE_WIN_SYSTEM_SOURCES})

add_library(plume_business STATIC ${BUSINESS_APP_SOURCES} ${BUSINESS_WIN_SOURCES} "${SRC}/UiMain.cpp")
set_target_properties(plume_business PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(plume_business PUBLIC ui_engine)

set(WX_EXTLIB_DIR "${CMAKE_BINARY_DIR}/extlib")
file(MAKE_DIRECTORY "${WX_EXTLIB_DIR}")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extlib/libz.a")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/extlib/libz.a"
                   "${WX_EXTLIB_DIR}/libz.a" COPYONLY)
endif()

add_executable(plume_ui "${SRC}/main.cpp")
target_include_directories(plume_ui PRIVATE "${SRC}" "${SRC}/core")
target_link_directories(plume_ui PRIVATE "${WX_EXTLIB_DIR}")
target_link_libraries(plume_ui PRIVATE plume_business)
if(MINGW)
    target_link_options(plume_ui PRIVATE ${WX_PLATFORM_LINK_OPTIONS})
endif()
set_target_properties(plume_ui PROPERTIES
    OUTPUT_NAME "Plume-UI"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}")
if(WIN32)
    # 软件图标：res/app.rc 经 windres 编进 exe（1 = 资源管理器图标；GLFW_ICON = GLFW 窗口类按名加载 → 窗口/任务栏图标）
    # 图标来源：tools/folder_icons/out/b/plume-ui.ico（母版）→ res/app.ico；顶栏 png：assets/images/ui/app_icon.png（plume-ui_256.png）
    target_sources(plume_ui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/res/app.rc")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/res/app.rc" PROPERTIES
        COMPILE_FLAGS "-I${CMAKE_CURRENT_SOURCE_DIR}/res")
endif()

add_custom_target(sync_runtime_assets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/themes" "${CMAKE_BINARY_DIR}/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/res" "${CMAKE_BINARY_DIR}/res"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts" "${CMAKE_BINARY_DIR}/scripts"
    COMMENT "同步 assets / themes / res / scripts（每次构建）"
    VERBATIM)
add_dependencies(plume_ui sync_runtime_assets)

# 规范自检进构建前置：tools/check_rules.ps1 违规直接让构建失败（不必手动记得跑）
# 两层防线之构建期层：check_rules 静态扫描（裸 new/散写 keyPressed/if(id=="")分派/超 1000 行/散 static 等）
find_program(PWSH_EXECUTABLE NAMES pwsh pwsh.exe)
if(PWSH_EXECUTABLE)
    add_custom_target(check_rules ALL
        COMMAND "${PWSH_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_rules.ps1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "规范自检 check_rules.ps1（违规使构建失败）"
        VERBATIM)
    add_dependencies(plume_ui check_rules)
else()
    message(WARNING "未找到 pwsh：check_rules 规范自检未接入构建（请装 PowerShell 7）")
endif()

# 体素引擎资源同步目标（sync_runtime_engine）已随 voxel 剥离删除

# 液体系统离线自测（不开窗口）：只用来验证流动逻辑，不随主程序发布
# 测试 exe 统一落在 ${CMAKE_BINARY_DIR}/tests，别和游戏本体混在同一个目录。
# 运行方式：在 build 根目录下 .\tests\fluid_test.exe（cwd 必须是 build 根，测试要读 assets/）
set(TEST_OUT_DIR "${CMAKE_BINARY_DIR}/tests")

# 液体真实配置探针：从 engine/blocks/*.lua 读注册表，验证液体属性解析与流动

# 引擎节拍计数器自测（core::Ticker）：反馈/动态间隔/注销
add_executable(ticker_test "${CMAKE_CURRENT_SOURCE_DIR}/tools/ticker_test.cpp")
target_include_directories(ticker_test PRIVATE "${SRC}" "${SRC}/core")
target_link_directories(ticker_test PRIVATE "${WX_EXTLIB_DIR}")
target_link_libraries(ticker_test PRIVATE plume_business)
set_target_properties(ticker_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TEST_OUT_DIR}")

# 脚本侧节拍接口自测（LuaHost + core::ticker）：ticker.now/dt/every/after 与脚本自写计数器
add_executable(lua_beat_test "${CMAKE_CURRENT_SOURCE_DIR}/tools/lua_beat_test.cpp")
target_include_directories(lua_beat_test PRIVATE "${SRC}" "${SRC}/core")
target_link_directories(lua_beat_test PRIVATE "${WX_EXTLIB_DIR}")
target_link_libraries(lua_beat_test PRIVATE plume_business)
set_target_properties(lua_beat_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TEST_OUT_DIR}")

# 掉落物液体推力自测：流动水能推走掉落物，推力值与玩家同一个 physLiquidPush

# 字体标记离线自测（ui/TextTag）：标签解析 / 切段 / 未知标签原样 / alpha 落到段
# 量宽与绘制需要真实 Font + 设备，不在自测里跑（宿主两条通路交肉眼验收）
add_executable(texttag_test "${CMAKE_CURRENT_SOURCE_DIR}/tools/texttag_test.cpp")
target_include_directories(texttag_test PRIVATE "${SRC}" "${SRC}/core" "${DEPS}/doctest")
target_link_directories(texttag_test PRIVATE "${WX_EXTLIB_DIR}")
# 只引 tagParse/tagStrip，但 TextTag.o 同文件里带着绘制（wctl → ui::appCtx），
# 两个静态库互相引用：用 LINK_GROUP 让链接器对这两个库反复扫描，别靠书架顺序。
target_link_libraries(texttag_test PRIVATE $<LINK_GROUP:RESCAN,plume_business,ui_engine>)
set_target_properties(texttag_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TEST_OUT_DIR}")

# P4 引擎核心离线单测（headless）：单位换算 / Screen 布局(拆分/比例/最大化/合并/序列化往返/迁移)
# / UndoStack(撤销/重做/深度上限/合并键) / i18n(切语言/缺省回退)；退出码 0 = 全过
add_executable(ui_core_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_core_test.cpp")
# P1-B 换成熟生态：doctest（MIT 单头，deps/doctest/doctest.h）
target_include_directories(ui_core_test PRIVATE "${SRC}" "${SRC}/core" "${DEPS}/doctest")
target_link_directories(ui_core_test PRIVATE "${WX_EXTLIB_DIR}")
target_link_libraries(ui_core_test PRIVATE $<LINK_GROUP:RESCAN,plume_business,ui_engine>)
set_target_properties(ui_core_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TEST_OUT_DIR}")
if(MINGW)
    target_link_options(ui_core_test PRIVATE ${WX_PLATFORM_LINK_OPTIONS})
endif()
if(TARGET check_rules)
    add_dependencies(ui_core_test check_rules)
endif()
