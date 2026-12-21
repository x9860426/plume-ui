-- ============================================================
-- 页面布局表（契约示例，阶段 1 定稿；运行时落盘路径见 08 分片 §7 阶段 3）
--
-- 两级 ID：
--   主 ID = 本文件名 / 顶层 id（float_1）；子 ID = 主ID-元素序号（float_1-1）。
--   序号从 1 起 +1，纯数值；不要路径斜杠、不要长串二进制。
--
-- 坐标口径：rect = {x, y, w, h}，基准画板 1920×1080 的像素，左上角起算。
--   加载器负责反算成编辑器内部的中心偏移（dx/dy）；Lua 侧只认左上角矩形。
--
-- 颜色两种写法（对齐现有颜色参数串）：
--   "t:令牌名" 跟随主题；"c:r,g,b" 裸色（0..1）。
--
-- 事件：onClick 只写事件名，不写函数；函数在交互层注册。
--   事件名格式：<主ID>.<元素名>.<事件>，如 float_1.use.click。
-- ============================================================

return {
  id      = "float_1",
  name    = "背包",
  version = 1,
  size    = { 1920, 1080 },

  layers = {
    -- 背景板：矢量方形 + 圆润 + 主题面板色
    {
      name   = "bg",
      id     = 1,
      type   = "shape",
      rect   = { 660, 340, 600, 400 },
      anchor = 4,
      shape  = "square",
      round  = 0.12,
      tint   = "t:panel_bg",
    },

    -- 标题文本
    {
      name   = "title",
      id     = 2,
      type   = "text",
      rect   = { 700, 380, 200, 40 },
      anchor = 0,
      text   = "背包",
      size   = 28,
      color  = "t:text",
      alignH = 0,
      alignV = 1,
    },

    -- 物品图标（贴图）
    {
      name   = "icon",
      id     = 3,
      type   = "image",
      rect   = { 1080, 400, 160, 160 },
      anchor = 0,
      src    = "images/ui/bag.png",
      aa     = true,
    },

    -- 使用按钮（交互控件）
    {
      name   = "use",
      id     = 4,
      type   = "control",
      rect   = { 700, 600, 160, 48 },
      anchor = 0,
      ctl    = "button",
      label  = "使用",
      onClick = "float_1.use.click",
      -- 参数袋：键 = 参数表里的稳定键（控件面板同一套），值按类型写（数值 / 布尔 / 颜色串）
      params = { btn_style = 2, text_scale = 120, text_color = "c:1.000,0.000,0.000,1.000" },
    },

    -- 关闭按钮（窗口功能按钮）
    {
      name   = "close",
      id     = 5,
      type   = "control",
      rect   = { 1200, 350, 56, 40 },
      anchor = 2,
      ctl    = "winbtns",
      onClick = "float_1.close.click",
    },
  },
}
