# gen_gl_shader_header.ps1 —— 共享 GLSL 函数体 → OpenGL 侧 C++ 头（宏形式）
#
# 为什么要它：GL 没有 shader 文件，着色器直接写在 C++ 的 raw string 里。为了不让同一段数学
#   在 VK（.glsl 源文件）和 GL（.cpp 里的拷贝）各存一份、改一边不改另一边，
#   这里把 .glsl 转成 `#define GL_xxx_TEXT R"UI_SHADER( ... )UI_SHADER"`，
#   GL 侧用相邻字面量拼接：R"(头部)" GL_xxx_TEXT R"(尾部)" —— 编译期就拼好，运行时零开销。
#
# 用法：
#   pwsh -File tools\gen_gl_shader_header.ps1            # 生成 / 更新 src\render\gl\gl_*.h
#   pwsh -File tools\gen_gl_shader_header.ps1 -Check     # 只校验（不一致则非零退出），CI / 提交前用
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$srcDir = Join-Path $root 'src\render\shaders'
$outDir = Join-Path $root 'src\render\gl'

# 共享源 → 生成头 → 宏名
$items = @(
    @{ src = 'ui_sdf.glsl';  out = 'gl_ui_sdf.h';  macro = 'GL_UI_SDF_TEXT' },
    @{ src = 'ui_luma.glsl'; out = 'gl_ui_luma.h'; macro = 'GL_UI_LUMA_TEXT' }
)

$checkOnly = $args -contains '-Check'
$dirty = 0

foreach ($it in $items) {
    $srcPath = Join-Path $srcDir $it.src
    $outPath = Join-Path $outDir $it.out
    if (!(Test-Path $srcPath)) { throw "缺少共享着色器源：$srcPath" }

    $text = [IO.File]::ReadAllText($srcPath).Replace("`r`n", "`n").TrimEnd()
    if ($text -cmatch 'UI_SHADER') { throw "$($it.src) 里出现了 UI_SHADER 定界符，raw string 会截断，先换定界符" }

    $sb = [Text.StringBuilder]::new()
    [void]$sb.AppendLine('#pragma once')
    [void]$sb.AppendLine('// 生成物，勿手改：由 tools\gen_gl_shader_header.ps1 从 src\render\shaders\' + $it.src + ' 生成。')
    [void]$sb.AppendLine('// 用途：GL 侧 raw string 里的相邻字面量拼接（' + $it.macro + '），与 VK 侧 #include 同一份文字。')
    [void]$sb.AppendLine('#define ' + $it.macro + ' R"UI_SHADER(')
    [void]$sb.AppendLine($text)
    [void]$sb.AppendLine(')UI_SHADER"')
    $content = $sb.ToString().Replace("`r`n", "`n")

    if ($checkOnly) {
        $old = if (Test-Path $outPath) { [IO.File]::ReadAllText($outPath).Replace("`r`n", "`n") } else { '' }
        if ($old -ne $content) {
            Write-Host "不同步：$($it.out) 与 $($it.src) 不一致（改了 .glsl 忘了跑本脚本）"
            $dirty++
        }
        continue
    }

    [IO.File]::WriteAllText($outPath, $content, [Text.UTF8Encoding]::new($false))
    Write-Host "已生成 $outPath"
}

if ($checkOnly) {
    # 除了「生成头与共享源一致」，还要挡住有人在 VK 的 frag 里把函数又抄回去（抄回去就又是一份实现）。
    $guard = @(
        @{ file = 'src\render\vk\UI.frag';      must = 'ui_sdf.glsl';  forbid = @('float sdfRoundedBox4(', 'float sdfRoundPolygon(', 'float sdPolygonN(', 'vec2 presetVert(') },
        @{ file = 'src\render\vk\UI_fsaa.frag'; must = 'ui_luma.glsl'; forbid = @('float luma(') }
    )
    foreach ($gr in $guard) {
        $p = Join-Path $root $gr.file
        if (!(Test-Path $p)) { Write-Host "缺少 $($gr.file)"; $dirty++; continue }
        $t = [IO.File]::ReadAllText($p)
        if ($t -notmatch [regex]::Escape($gr.must)) { Write-Host "$($gr.file) 没有引用 $($gr.must)（共享体不在唯一出处了）"; $dirty++ }
        foreach ($bad in $gr.forbid) {
            if ($t -match [regex]::Escape($bad)) { Write-Host "$($gr.file) 里又内联了 $bad —— 共享函数只许留在 .glsl 里"; $dirty++ }
        }
    }

    if ($dirty -gt 0) { exit 1 }
    Write-Host '着色器单源检查通过：生成头与共享源一致，VK 侧未内联重复。'
}
