-- 控件种类表（08 分片 §6.5）：种类清单 + 元数据（显示名 / 默认尺寸 / 默认文字 / 状态位）。
-- 编辑器与运行时同读这一份；参数 schema 行表暂留 C++（阶段 4b 再搬）。
--
-- order：面板展示位顺序（展示位 → 种类稳定键）；新增控件只往后追加键，不插位，
--        避免已存工程的展示下标错位。
-- controls[键]：该种类元数据。
--   name    显示名（卡片 / 层级行 / 属性面板共用）
--   w / h   默认世界尺寸（设计像素）
--   text    默认文字（空 = 不带文字）
--   segs    分段类控件的分段数（其余 0）
--   hasOn   有「选中」状态（开关 / 复选框）
--   hasVal  有数值（滑动条 / 计数器 / 进度 / 环形）
--   hasIdx  有选中项（下拉 / 分段 / 页签）
--   hasText  标签文字参与绘制
return {
  order = {
    "switch", "slider", "counter", "input", "check", "dropdown",
    "segmented", "seg_v", "tab_h", "tab_v", "button", "textbtn",
    "progress", "ring", "palette", "cells", "winbtns", "scrollbox",
    "sandbox", "divider", "fold", "fold_frame",
    "superbtn", "opt_switch",
  },
  controls = {
    switch =      { name = "开关",     w = 400, h = 90,  text = "开关项",     segs = 0, hasOn = true,  hasVal = false, hasIdx = false, hasText = true  },
    slider =      { name = "滑动条",   w = 560, h = 80,  text = "",           segs = 0, hasOn = false, hasVal = true,  hasIdx = false, hasText = false },
    counter =     { name = "计数器",   w = 340, h = 100, text = "数量",       segs = 0, hasOn = false, hasVal = true,  hasIdx = false, hasText = false },
    input =       { name = "输入框",   w = 560, h = 100, text = "请输入文字", segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = true  },
    check =       { name = "复选框",   w = 380, h = 90,  text = "同意条款",   segs = 0, hasOn = true,  hasVal = false, hasIdx = false, hasText = true  },
    dropdown =    { name = "下拉按钮", w = 460, h = 100, text = "请选择",     segs = 0, hasOn = false, hasVal = false, hasIdx = true,  hasText = true  },
    segmented =   { name = "分段按钮", w = 560, h = 100, text = "全部",       segs = 3, hasOn = false, hasVal = false, hasIdx = true,  hasText = true  },
    seg_v =       { name = "分段·竖",  w = 220, h = 300, text = "全部",       segs = 3, hasOn = false, hasVal = false, hasIdx = true,  hasText = true  },
    tab_h =       { name = "页签·横",  w = 560, h = 90,  text = "页签",       segs = 2, hasOn = false, hasVal = false, hasIdx = true,  hasText = true  },
    tab_v =       { name = "页签·竖",  w = 260, h = 360, text = "页签",       segs = 2, hasOn = false, hasVal = false, hasIdx = true,  hasText = true  },
    button =      { name = "按钮",     w = 300, h = 90,  text = "按钮",       segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = true  },
    textbtn =     { name = "文本按钮", w = 300, h = 80,  text = "文本按钮",   segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = true  },
    progress =    { name = "进度条",   w = 560, h = 70,  text = "进度",       segs = 0, hasOn = false, hasVal = true,  hasIdx = false, hasText = false },
    ring =        { name = "环形进度", w = 180, h = 180, text = "进度",       segs = 0, hasOn = false, hasVal = true,  hasIdx = false, hasText = false },
    palette =     { name = "调色板",   w = 240, h = 90,  text = "颜色",       segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = true  },
    cells =       { name = "格子",      w = 400, h = 300, text = "",           segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    winbtns =     { name = "窗口按钮", w = 300, h = 56,  text = "",           segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    scrollbox =   { name = "滚轮容器", w = 360, h = 300, text = "列表",       segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    sandbox =     { name = "沙盘",      w = 480, h = 300, text = "沙盘",       segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    divider =     { name = "分割线",   w = 720, h = 480, text = "",           segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    fold =        { name = "折叠",      w = 400, h = 300, text = "折叠标题",   segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = true  },
    fold_frame =  { name = "折叠框架", w = 400, h = 300, text = "",           segs = 0, hasOn = false, hasVal = false, hasIdx = false, hasText = false },
    superbtn =    { name = "超级按钮", w = 160, h = 160, text = "",           segs = 0, hasOn = true,  hasVal = false, hasIdx = false, hasText = false },
    opt_switch =  { name = "选项切换器", w = 440, h = 100, text = "选项",       segs = 0, hasOn = false, hasVal = false, hasIdx = true,  hasText = false },
  },

  -- ============================================================
  -- 参数行表（阶段 4b：08 分片 §6.5 / §6.5.1）
  --
  --   键 = 控件种类稳定键（与上面的 controls / order 同一套键）。
  --         某个键没写 = 该类还没搬数据，编辑器回落 C++ 静态表（双轨过渡，逐类收编）。
  --   行字段：
  --     key     稳定参数键（小写；C++ 侧维护 键 ↔ Pid 静态桥接，键永不复用）
  --     label   行标签（面板显示）
  --     type    行类型 num / drop / text / toggle / color / font / opt2 / bind
  --     mn/mx/step/def   num 行的范围、步长、默认值；opt2 行的两格值（mn 左 / mx 右）
  --     opts    选项：字符串数组 = 本地纯展示选项；
  --             "@组键" = 与游戏 ID 绑定的样式/图案选项，文案单源仍在 C++ StyleTpl
  --             （@sw_style / @sw_extra / @sl_style / @dd_style）
  --     section 分组 0 基础 / 1 结构 / 2 外观（省略 = 0）
  --
  --   竖向分段 / 竖向页签复用横向同一张表（segmented / tab_h），不重复写。
  -- ============================================================
  params = {
    opt_switch = {
      { key = "opts",        label = "选项（逗号分隔）", type = "text", section = 1 },
      { key = "idx",         label = "默认选中（1起）",   type = "num",  mn = 1, mx = 31, step = 1, def = 1, section = 1 },
      { key = "text_scale",  label = "文字大小",         type = "num",  mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_font",   label = "文字字体",         type = "font" },
      { key = "text_color",  label = "文字颜色",         type = "color", section = 2 },
      { key = "round",       label = "圆润值",           type = "num",  mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式",         type = "drop", section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },    switch = {
      { key = "label",          label = "标签文字",         type = "text" },
      { key = "sw_style",       label = "开关模板",         type = "drop",  opts = "@sw_style" },
      { key = "sw_pattern",     label = "开关图案",         type = "drop",  opts = "@sw_extra" },
      { key = "label_pos",      label = "文字位置",         type = "drop",  opts = { "左", "右", "不显示" } },
      { key = "on_side",        label = "选项位置",         type = "opt2",  mn = 0, mx = 0, def = 1, opts = { "口：左", "口：右" } },
      { key = "text_font",      label = "文字字体",         type = "font" },
      { key = "text_scale",     label = "文字大小",         type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "on",             label = "默认选中",         type = "toggle" },
      { key = "disabled",       label = "不可用状态",       type = "toggle" },
      { key = "toggle_size",    label = "按钮大小",         type = "num",   mn = 50, mx = 200, step = 5, def = 100 },
      { key = "text_color",     label = "文字颜色",         type = "color", section = 2 },
      { key = "hover_text",     label = "停留文字颜色",     type = "color", section = 2 },
      { key = "sel_text_color", label = "选中文字颜色",     type = "color", section = 2 },
      { key = "hover_sel_text", label = "选中停留文字颜色", type = "color", section = 2 },
      { key = "off_bg",         label = "关闭颜色",         type = "color", section = 2 },
      { key = "ctl_color",      label = "开启颜色",         type = "color", section = 2 },
      { key = "hover_bg",       label = "停留颜色",         type = "color", section = 2 },
      { key = "hover_sel_bg",   label = "开启停留颜色",     type = "color", section = 2 },
      { key = "knob_color",     label = "滑块颜色",         type = "color", section = 2 },
    },
    slider = {
      { key = "sl_style",    label = "滑块模板",     type = "drop",  opts = "@sl_style" },
      { key = "knob",        label = "滑块大小",     type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "min",         label = "最小值",       type = "num",   mn = -9999, mx = 9999, step = 1, def = 0 },
      { key = "max",         label = "最大值",       type = "num",   mn = -9999, mx = 9999, step = 1, def = 100 },
      { key = "val",         label = "默认值",       type = "num",   mn = 0, mx = 100, step = 1, def = 0 },
      { key = "show_val",    label = "显示值",       type = "drop",  opts = { "不显示", "百分比（10.22%）", "分数（10/46）", "数值（10.22）" } },
      { key = "val_pos",     label = "显示值位置",   type = "drop",  def = 1, opts = { "文本｜滑动条", "滑动条｜文本", "居中（滑块内）" } },
      { key = "gap",         label = "文字间距",     type = "num",   mn = 0, mx = 60, step = 1, def = 0 },
      { key = "disabled",    label = "不可用状态",   type = "toggle" },
      { key = "text_font",   label = "文字字体",     type = "font" },
      { key = "text_scale",  label = "文字大小",     type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色",     type = "color", section = 2 },
      { key = "hover_text",  label = "停留文字颜色", type = "color", section = 2 },
      { key = "track_color", label = "轨道颜色",     type = "color", section = 2 },
      { key = "fill_color",  label = "填充颜色",     type = "color", section = 2 },
      { key = "knob_color",  label = "滑块颜色",     type = "color", section = 2 },
      { key = "hover_bg",    label = "停留颜色",     type = "color", section = 2 },
      { key = "hover_sel_bg",label = "停留滑块颜色", type = "color", section = 2 },
    },
    counter = {
      { key = "val",         label = "默认值",   type = "num",   mn = 0, mx = 999, step = 1, def = 0 },
      { key = "text_scale",  label = "文字大小", type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色", type = "color", section = 2 },
      { key = "text_font",   label = "文字字体", type = "font" },
      { key = "round",       label = "圆润值",   type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式", type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    input = {
      { key = "label",       label = "占位文字", type = "text" },
      { key = "text_scale",  label = "文字大小", type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色", type = "color", section = 2 },
      { key = "text_font",   label = "文字字体", type = "font" },
      { key = "round",       label = "圆润值",   type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式", type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    check = {
      { key = "label",          label = "标签文字",     type = "text" },
      { key = "on",             label = "默认选中",     type = "toggle" },
      { key = "text_scale",     label = "文字大小",     type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",     label = "文字颜色",     type = "color", section = 2 },
      { key = "hover_text",     label = "停留文字颜色", type = "color", section = 2 },
      { key = "sel_text_color", label = "选中文字颜色", type = "color", section = 2 },
      { key = "text_font",      label = "文字字体",     type = "font" },
      { key = "off_bg",         label = "未选中颜色",   type = "color", section = 2 },
      { key = "sel_bg",         label = "选中颜色",     type = "color", section = 2 },
      { key = "tick_color",     label = "勾颜色",       type = "color", section = 2 },
      { key = "hover_bg",       label = "停留颜色",     type = "color", section = 2 },
      { key = "hover_sel_bg",   label = "停留选中颜色", type = "color", section = 2 },
    },
    dropdown = {
      { key = "opts",        label = "选项（逗号分隔）",     type = "text", section = 1 },
      { key = "sel_text",    label = "选中项（填选项原文）", type = "text" },
      { key = "dd_style",    label = "下拉按钮风格",         type = "drop", opts = "@dd_style" },
      { key = "text_scale",  label = "文字大小",             type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色",             type = "color", section = 2 },
      { key = "text_font",   label = "文字字体",             type = "font" },
      { key = "round",       label = "圆润值",               type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式",             type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    -- 分段按钮 / 分段·竖（同一张表）：**结构 + 整体外观**
    -- 每段的 底/停留/字色/透明度 归「各段文字」的槽位卡片；
    -- 想让全部段一个色，用下面的「集体」两行（一次管全部段，槽位里单独填的仍优先）。
    segmented = {
      { key = "segs",          label = "段数",               type = "num",  mn = 2, mx = 32, step = 1, def = 3, section = 1 },
      { key = "seg_vis",       label = "显示段数（0=全部）", type = "num",  mn = 0, mx = 16, step = 1, def = 0, section = 1 },
      { key = "seg_labels",    label = "各段文字",           type = "text", section = 1 },
      { key = "idx",           label = "选中段",             type = "num",  mn = 0, mx = 31, step = 1, def = 0, section = 1 },
      { key = "text_scale",    label = "文字大小",           type = "num",  mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_font",     label = "文字字体",           type = "font" },
      { key = "tab_gap",       label = "间隔",               type = "num",  mn = 0, mx = 320, step = 1, def = 0, section = 2 },
      { key = "seg_igap",      label = "图标与文本间隔",     type = "num",  mn = 0, mx = 200, step = 1, def = 4, section = 2 },
      { key = "icon_pos",      label = "图标位置",           type = "drop", section = 2, def = 0, opts = { "左", "右", "上", "下" } },
      { key = "seg_mode",      label = "内容模式",           type = "drop", section = 2, def = 0, opts = { "混合（图标+文本）", "只文本", "只图标" } },

      { key = "seg_xoff",      label = "内容左右偏移",           type = "num", mn = -1000, mx = 1000, step = 1, def = 0, section = 2 },
      { key = "text_alpha",    label = "文字透明度",         type = "num",  mn = 0, mx = 100, step = 5, def = 100, section = 2 },
      { key = "round",         label = "圆润值",             type = "num",  mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",    label = "圆润模式",           type = "drop", section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
      -- 颜色编辑模式：集体 = 下面四条色 + 集体透明度一次管全部段；专属 = 回到段卡片里逐段设
      { key = "color_mode",    label = "颜色编辑",           type = "drop", section = 2, def = 0, opts = { "集体编辑", "每段专属" } },
      { key = "off_bg",        label = "常态色（集体）",     type = "color", section = 2 },
      { key = "hover_bg",      label = "停留色（集体）",     type = "color", section = 2 },
      { key = "sel_bg",        label = "选中色（集体）",     type = "color", section = 2 },
      { key = "text_color",    label = "字色（集体）",       type = "color", section = 2 },
      { key = "seg_alpha_all", label = "透明度（集体）",     type = "num",  mn = 0, mx = 100, step = 5, def = 100, section = 2 },
    },
    button = {
      { key = "label",          label = "按钮文字（图标|文本）", type = "text" },
      { key = "btn_style",      label = "模板",             type = "drop",  opts = { "跟随系统", "系统默认", "方形", "圆润" } },
      { key = "disabled",       label = "不可用状态",       type = "toggle" },
      { key = "on",             label = "开启状态",         type = "toggle" },
      { key = "btn_color",      label = "按钮颜色",         type = "color", section = 2 },
      { key = "text_scale",     label = "文字大小",         type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",     label = "文字颜色",         type = "color", section = 2 },
      { key = "text_font",      label = "文字字体",         type = "font" },
      { key = "hover_bg",       label = "停留颜色",         type = "color", section = 2 },
      { key = "hover_text",     label = "停留文字颜色",     type = "color", section = 2 },
      { key = "sel_bg",         label = "开启颜色",         type = "color", section = 2 },
      { key = "sel_text_color", label = "开启文字颜色",     type = "color", section = 2 },
      { key = "hover_sel_bg",   label = "开启停留颜色",     type = "color", section = 2 },
      { key = "hover_sel_text", label = "开启停留文字颜色", type = "color", section = 2 },
      { key = "seg_igap",       label = "图标与文本间隔",   type = "num",   mn = 0, mx = 200, step = 1, def = 4, section = 2 },
      { key = "icon_pos",       label = "图标位置",         type = "drop",  section = 2, def = 0, opts = { "左", "右", "上", "下" } },
      { key = "seg_mode",       label = "内容模式",         type = "drop",  section = 2, def = 0, opts = { "混合（图标+文本）", "只文本", "只图标" } },

      { key = "seg_xoff",       label = "内容左右偏移",         type = "num",  mn = -1000, mx = 1000, step = 1, def = 0, section = 2 },
      { key = "text_alpha",     label = "文字透明度",       type = "num",   mn = 0, mx = 100, step = 5, def = 100, section = 2 },
      { key = "round",          label = "圆润值",           type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",     label = "圆润模式",         type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    textbtn = {
      { key = "label",       label = "按钮文字",       type = "text" },
      { key = "disabled",    label = "不可用状态",     type = "toggle" },
      { key = "text_scale",  label = "文字大小",       type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色",       type = "color", section = 2 },
      { key = "underline",   label = "显示下划线",     type = "toggle", section = 2 },
      { key = "text_font",   label = "文字字体",       type = "font" },
      { key = "hover_text",  label = "停留文字颜色",   type = "color", section = 2 },
    },
    progress = {
      { key = "sl_style",    label = "模板",         type = "drop",  opts = "@sl_style" },
      { key = "val",         label = "进度值",       type = "num",   mn = 0, mx = 100, step = 1, def = 0 },
      { key = "show_pct",    label = "显示百分比",   type = "toggle", section = 2 },
      { key = "text_pos",    label = "文字位置",     type = "drop",  section = 2, def = 1, opts = { "左", "右", "居中" } },
      { key = "text_font",   label = "文字字体",     type = "font" },
      { key = "text_scale",  label = "文字大小",     type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色",     type = "color", section = 2 },
      { key = "round",       label = "圆润值",       type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式",     type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    -- 页签·横 / 页签·竖（同一张表）：同分段，每页颜色归「各页标题」槽位卡片；
    -- 全部页同色就在表尾用「集体」两行设一次。
    tab_h = {
      { key = "segs",         label = "页数",               type = "num",  mn = 2, mx = 32, step = 1, def = 2, section = 1 },
      { key = "seg_vis",      label = "显示页数（0=全部）", type = "num",  mn = 0, mx = 16, step = 1, def = 0, section = 1 },
      { key = "seg_labels",   label = "各页标题",           type = "text", section = 1 },
      { key = "idx",          label = "当前页",             type = "num",  mn = 0, mx = 31, step = 1, def = 0, section = 1 },
      { key = "tab_gap",      label = "间隔",               type = "num",  mn = 0, mx = 320, step = 1, def = 2, section = 2 },
      { key = "seg_igap",     label = "图标与文本间隔",     type = "num",  mn = 0, mx = 200, step = 1, def = 4, section = 2 },
      { key = "icon_pos",     label = "图标位置",           type = "drop", section = 2, def = 0, opts = { "左", "右", "上", "下" } },
      { key = "seg_mode",     label = "内容模式",           type = "drop", section = 2, def = 0, opts = { "混合（图标+文本）", "只文本", "只图标" } },

      { key = "seg_xoff",     label = "内容左右偏移",           type = "num", mn = -1000, mx = 1000, step = 1, def = 0, section = 2 },
      { key = "text_alpha",   label = "文字透明度",         type = "num",  mn = 0, mx = 100, step = 5, def = 100, section = 2 },
      { key = "text_scale",   label = "文字大小",           type = "num",  mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_font",    label = "文字字体",           type = "font" },
      { key = "round",        label = "圆润值",             type = "num",  mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",   label = "圆润模式",           type = "drop", section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
      -- 颜色编辑模式：集体 = 下面四条色 + 集体透明度一次管全部页；专属 = 回到页卡片里逐页设
      { key = "color_mode",   label = "颜色编辑",           type = "drop", section = 2, def = 0, opts = { "集体编辑", "每页专属" } },
      { key = "off_bg",       label = "常态色（集体）",     type = "color", section = 2 },
      { key = "hover_bg",     label = "停留色（集体）",     type = "color", section = 2 },
      { key = "sel_bg",       label = "选中色（集体）",     type = "color", section = 2 },
      { key = "text_color",   label = "字色（集体）",       type = "color", section = 2 },
      { key = "seg_alpha_all", label = "透明度（集体）",    type = "num",  mn = 0, mx = 100, step = 5, def = 100, section = 2 },
    },
    ring = {
      { key = "val",         label = "进度值",             type = "num",   mn = 0, mx = 100, step = 1, def = 0 },
      { key = "ring_w",      label = "环宽（0=跟随系统）", type = "num",   mn = 0, mx = 40, step = 1, def = 0, section = 2 },
      { key = "text_scale",  label = "文字大小",           type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色",           type = "color", section = 2 },
      { key = "text_font",   label = "文字字体",           type = "font" },
    },
    palette = {
      { key = "label_pos",   label = "文字位置", type = "drop",   def = 1, opts = { "左", "右", "不显示" } },
      { key = "text_scale",  label = "文字大小", type = "num",    mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "文字颜色", type = "color" },
      { key = "text_font",   label = "文字字体", type = "font" },
      { key = "show_alpha",  label = "透明度",   type = "toggle", def = 1 },
      { key = "color_fmt",   label = "色值写法", type = "drop",   opts = { "#FF0000-222", "(255,0,0)-222" } },
    },
    cells = {
      { key = "cell_size",   label = "格子宽",   type = "num",   mn = 8, mx = 512, step = 1, def = 100, section = 1 },
      { key = "cell_h",      label = "格子高",   type = "num",   mn = 8, mx = 512, step = 1, def = 100, section = 1 },
      { key = "cell_gap",    label = "格子间隔", type = "num",   mn = 0, mx = 320, step = 1, def = 4, section = 2 },
      { key = "cell_round",  label = "格子圆润", type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "cell_count",  label = "格子数量", type = "num",   mn = 0, mx = 1024, step = 1, def = 0, section = 1 },
      { key = "cell_color",  label = "格子颜色", type = "color", section = 2 },
    },
    fold = {
      { key = "label",       label = "标题文字",       type = "text" },
      { key = "fold_open",   label = "默认展开",       type = "toggle", def = 1 },
      { key = "fold_head",   label = "标题高度",       type = "num",   mn = 24, mx = 96, step = 1, def = 34, section = 1 },
      { key = "fold_mark",   label = "三角位置",       type = "opt2",  mn = 0, mx = 1, opts = { "右", "左" }, section = 1 },
      { key = "text_scale",  label = "标题文字大小",   type = "num",   mn = 50, mx = 300, step = 5, def = 100 },
      { key = "text_color",  label = "标题文字颜色",   type = "color", section = 2 },
      { key = "fold_card",   label = "卡片底色",       type = "color", section = 2 },
      { key = "fold_headbg", label = "标题条底色",     type = "color", section = 2 },
      { key = "fold_body",   label = "内容区底色",     type = "color", section = 2 },
      { key = "fold_markc",  label = "三角颜色",       type = "color", section = 2 },
      { key = "round",       label = "圆润值",         type = "num",   mn = 0, mx = 64, step = 1, def = 0, section = 2 },
      { key = "round_mode",  label = "圆润模式",       type = "drop",  section = 2, opts = { "跟随系统", "等比例圆润", "拉伸圆润" } },
    },
    fold_frame = {
      { key = "fold_open",   label = "默认展开",       type = "toggle", def = 1 },
    },
    divider = {
      { key = "div_style",   label = "样式",  type = "drop",  opts = "@div_style" },
      { key = "div_dir",     label = "方向",  type = "opt2",  mn = 0, mx = 1, opts = { "左右", "上下" } },
      { key = "div_bind",    label = "绑定1", type = "bind" },
      { key = "div_bind2",   label = "绑定2", type = "bind" },
    },
    winbtns = {
      { key = "wb_btns",     label = "按钮：名称|底|停留|图标色|png|启用", type = "text" },
    },
    scrollbox = {
      { key = "sb_dir",      label = "方向",   type = "drop", opts = { "竖向", "横向", "不限制" } },
      { key = "sb_bar",      label = "滚动条", type = "drop", opts = { "跟随系统", "系统默认（细轨）", "胶囊·带上下按钮", "胶囊·无按钮", "隐藏" } },
    },
    sandbox = {
      { key = "sb_w",        label = "宽（0=无限）", type = "num", mn = 0, mx = 1000000, step = 1, def = 0, section = 1 },
      { key = "sb_h",        label = "高（0=无限）", type = "num", mn = 0, mx = 1000000, step = 1, def = 0, section = 1 },
    },
    -- 超级按钮：**不画按钮底**，元素框就是图的框（元件那套）。
    -- 四段分组（secs 自己起名）：主图 / 副图 / 文本 / 外观（状态与乘色），
    -- 每层的颜色和几何都收在同一段里，不用再跨段找。
    superbtn = {
      secs = { "主图", "副图", "文本", "外观" },
      { key = "img",          label = "主图（图片/矢量）", type = "image" },
      { key = "img_fit",      label = "主图填充",        type = "drop",  def = 2, opts = { "适应（等比留白）", "铺满（等比裁切）", "拉伸铺满" } },
      { key = "img_pad",      label = "内容内边距%",     type = "num",   mn = 0, mx = 40, step = 1, def = 0 },
      { key = "sup_tint",     label = "主图乘色",        type = "color" },
      { key = "sup_alpha",    label = "主图透明度%",     type = "num",   mn = 0, mx = 100, step = 1, def = 100 },
      { key = "sup_anch",     label = "主图锚点",        type = "drop",  def = 4, opts = { "左上", "上", "右上", "左", "中", "右", "左下", "下", "右下" } },
      { key = "sup_size",     label = "主图大小%",       type = "num",   mn = 5, mx = 200, step = 1, def = 100 },
      { key = "sup_dx",       label = "主图左右偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0 },
      { key = "sup_dy",       label = "主图上下偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0 },
      { key = "img2",         label = "副图（图片/矢量）", type = "image", section = 1 },
      { key = "img2_fit",     label = "副图填充",        type = "drop",  def = 0, section = 1, opts = { "适应（等比留白）", "铺满（等比裁切）", "拉伸铺满" } },
      { key = "img2_tint",    label = "副图乘色",        type = "color", section = 1 },
      { key = "img2_hover",   label = "副图停留乘色",    type = "color", section = 1 },
      { key = "img2_alpha",   label = "副图透明度%",     type = "num",   mn = 0, mx = 100, step = 1, def = 100, section = 1 },
      { key = "img2_anch",    label = "副图锚点",        type = "drop",  def = 4, section = 1, opts = { "左上", "上", "右上", "左", "中", "右", "左下", "下", "右下" } },
      { key = "img2_size",    label = "副图大小%",       type = "num",   mn = 2, mx = 200, step = 1, def = 40, section = 1 },
      { key = "img2_dx",      label = "副图左右偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0, section = 1 },
      { key = "img2_dy",      label = "副图上下偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0, section = 1 },
      { key = "sup_text",     label = "文本内容",        type = "text",  section = 2 },
      { key = "text_font",    label = "文本字体",        type = "font",  section = 2 },
      { key = "sup_tcolor",   label = "文本乘色",        type = "color", section = 2 },
      { key = "sup_thover",   label = "文本停留色",      type = "color", section = 2 },
      { key = "sup_tsize",    label = "文本大小%",       type = "num",   mn = 4, mx = 100, step = 1, def = 18, section = 2 },
      { key = "sup_talpha",   label = "文本透明度%",     type = "num",   mn = 0, mx = 100, step = 1, def = 100, section = 2 },
      { key = "sup_tanch",    label = "文本锚点",        type = "drop",  def = 7, section = 2, opts = { "左上", "上", "右上", "左", "中", "右", "左下", "下", "右下" } },
      { key = "sup_tdx",      label = "文本左右偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0, section = 2 },
      { key = "sup_tdy",      label = "文本上下偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0, section = 2 },
      { key = "sup_talign",   label = "文本对齐",        type = "drop",  def = 1, section = 2, opts = { "左", "中", "右" } },
      { key = "sup_tshadow",  label = "文本阴影",        type = "toggle", section = 2 },
      { key = "sup_tshdist",  label = "阴影距离%",       type = "num",   mn = 0, mx = 20, step = 1, def = 2, section = 2 },
      { key = "sup_tshang",   label = "阴影角度",        type = "num",   mn = 0, mx = 360, step = 15, def = 90, section = 2 },
      { key = "sup_tshcolor", label = "阴影颜色",        type = "color", section = 2 },
      { key = "sup_tstroke",  label = "描边粗细%",       type = "num",   mn = 0, mx = 10, step = 1, def = 0, section = 2 },
      { key = "sup_tstrokec", label = "描边颜色",        type = "color", section = 2 },
      { key = "sup_num",      label = "数量（数值）",    type = "text",  section = 2 },
      { key = "sup_nsize",    label = "数量大小%",       type = "num",   mn = 4, mx = 100, step = 1, def = 22, section = 2 },
      { key = "sup_ndx",      label = "数量左右偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = -10, section = 2 },
      { key = "sup_ndy",      label = "数量上下偏移%",   type = "num",   mn = -100, mx = 100, step = 1, def = 0, section = 2 },
      { key = "sup_nalpha",   label = "数量透明度%",     type = "num",   mn = 0, mx = 100, step = 1, def = 100, section = 2 },
      { key = "sup_ncolor",   label = "数量颜色",        type = "color", section = 2 },
      { key = "sup_nhover",   label = "数量停留色",      type = "color", section = 2 },
      { key = "disabled",     label = "不可用状态",      type = "toggle", section = 3 },
      { key = "on",           label = "开启状态",        type = "toggle", section = 3 },
      { key = "hover_bg",     label = "停留乘色（主图）", type = "color", section = 3 },
      { key = "sel_bg",       label = "开启乘色（主图）", type = "color", section = 3 },
      { key = "hover_sel_bg", label = "开启停留乘色（主图）", type = "color", section = 3 },
    },
  },
}
