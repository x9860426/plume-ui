-- AI生成
-- ============================================================
-- core 层样例（权重 2：游戏开发核心层级）
-- 只演示只读查询：主题套数 / 当前主题名。
-- 2026-11-19 用户要求：内容层不得改全局主题颜色，
--   因此 ui.theme.color 已从 Lua API 删除，这里也不再改任何 UI 底色/强调色。
-- ============================================================

log("core: 主题共 %d 套，当前=%s", ui.theme.count(), ui.theme.name())

on("world_ready", function(seed, heightLimit)
    log("core: world_ready seed=%d 高度=%d", seed, heightLimit)
end)
