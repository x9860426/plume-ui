-- ============================================================
-- 文件读取和修改（软件层级窗口，core 层注册）
--
-- 分工（2026-12-13 用户口径）：
--   模组（mod 层）注册的窗只允许落底层级（LAYER_PLAYER，绑游戏画面底）；
--   软件用的窗由 core 层注册，可以放软件层级（LAYER_DEV=2）或警告层级（LAYER_GLOBAL=3）。
--   本窗属软件功能 → core 注册，layer=2。
--
-- 界面 = 页面表 assets/ui/pages/file_edit.lua（静态外壳：标题 / 路径行 / 按钮条 / 列表占位）。
-- 文件能力 = fs.*（C++ 一处实现：core/Assets 读写 + plat::IFileSystem 枚举），
--   读/列/存在/打开对所有脚本开放；写/新建/删除/改名只给 core、mod。
-- 路径一律夹在工程目录内（越界拒绝）。
--
-- 本脚本只做：注册窗 + 接按钮事件。列表区绘制与「5 处系统对话框替换」在文件模块里做。
-- ============================================================

local ROOT = fs.root()
local curDir = "assets"          -- 相对工程根；列表用 fs.list 读
local curFile = nil

local function register()
    local ok = ui.window.register("file_edit", {
        title = "文件读取和修改",
        w = 900, h = 620,
        minW = 640, minH = 420,
        layer = 2,                               -- 软件层级（core 才允许 2/3）
        page = "file_edit",
        flags = { "draggable", "resizable", "floating", "no_title_bar", "has_close", "auto_zorder" },
    })
    log("[file_edit] 注册=%s 根=%s", tostring(ok), ROOT)
    return ok
end

local function countDir(dir)
    local items = fs.list(dir)
    if not items then return -1 end
    return #items
end

on("file_edit.up", function()
    -- 上一层：去掉最后一段；到顶就停在工程根
    local p = curDir
    local cut = p:match("(.*)/[^/]*$")
    curDir = (cut and cut ~= "" and cut) or "."
    log("[file_edit] 上一级 → %s（%d 项）", curDir, countDir(curDir))
end)

on("file_edit.refresh", function()
    log("[file_edit] 刷新 %s（%d 项）", curDir, countDir(curDir))
end)

on("file_edit.open", function()
    if not curFile then
        ui.toast("先在列表里选一个文件")
        return
    end
    if fs.exists(curFile) then
        fs.open(curFile)
        log("[file_edit] 打开 %s", curFile)
    else
        ui.toast("文件不存在：" .. curFile)
    end
end)

on("file_edit.save", function()
    if not curFile then
        ui.toast("还没打开文件")
        return
    end
    -- 保存 = 把当前读到的内容原样写回（编辑框内容由文件模块给；这里留通路）
    local text = fs.read(curFile)
    if not text then
        ui.toast("读不到文件：" .. curFile)
        return
    end
    log("[file_edit] 保存 %s（%d 字节）", curFile, #text)
end)

-- 自检开关：存在 assets/config/file_edit_auto.txt 时，进世界后自动开一次（冒烟验证用），平时不弹
local function autoIfAsked()
    if fs.exists("assets/config/file_edit_auto.txt") then
        on("world_ready", function()
            log("[file_edit] auto open -> %d", ui.window.open("file_edit"))
        end)
    end
end

register()
autoIfAsked()
