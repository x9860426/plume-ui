// AI生成
#pragma once
// Plume UI 引擎版本号（版本标记唯一源）
//
// 升版规则：
//   1) UI 引擎公共代码升一版 → 改这里两行（版本 + 日期），并在引擎根 `引擎版本.md` 补一行版本记录；
//   2) 同步到使用方副本（Vastbox / minixlu 的 src/core/Version.h 与本文件保持一致），
//      并更新平台 `规范/按需/项目/说明.md` 的「UI 引擎版本」表；
//   3) 只改使用方自己的业务代码、不动 UI 公共代码 → 不升版本号。
// 启动日志打印：[engine] Plume UI 1.1.0 (2026-12-21)
#define PLUME_UI_VERSION      "1.1.0"
#define PLUME_UI_VERSION_DATE "2026-12-21"