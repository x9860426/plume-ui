# compile_ui_shaders.ps1 —— VK UI 着色器源码 → SPIR-V → ui_shaders.h
#
# 用途：UI.vert / UI.frag 是 VK UI 着色器的唯一源码。任何改动都必须跑本脚本
#       重新生成 src/render/vk/ui_shaders.h（exe 里编的是那份 uint32 数组），
#       否则改了 GLSL 也不会生效（本项目踩过：源码和固化进 exe 的 SPIR-V 脱节）。
#
# 用法：pwsh -File src\render\vk\compile_ui_shaders.ps1 [-SdkRoot D:\VulkanSDK\1.3.x]
#
# 依赖：glslangValidator.exe（Vulkan SDK）。查找顺序：
#   1) -SdkRoot 参数（本机 SDK 不在默认位置时用这个，不要把本机路径写死进脚本）
#   2) 环境变量 VULKAN_SDK
#   3) %ProgramFiles%\VulkanSDK\<版本>（官方安装器的默认位置）
#   4) PATH 里的 glslangValidator

param([string]$SdkRoot = '')

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

function Find-Tool($name) {
    $cands = @()
    if ($SdkRoot) { $cands += (Join-Path $SdkRoot "Bin\$name") }
    if ($env:VULKAN_SDK) { $cands += (Join-Path $env:VULKAN_SDK "Bin\$name") }
    $roots = @()
    if ($env:ProgramFiles) { $roots += (Join-Path $env:ProgramFiles 'VulkanSDK') }
    if (${env:ProgramFiles(x86)}) { $roots += (Join-Path ${env:ProgramFiles(x86)} 'VulkanSDK') }
    foreach ($r in $roots) {
        if (Test-Path -LiteralPath $r) {
            Get-ChildItem -LiteralPath $r -Directory | Sort-Object Name -Descending |
                ForEach-Object { $cands += (Join-Path $_.FullName "Bin\$name") }
        }
    }
    $cands += $name      # PATH
    foreach ($c in $cands) {
        $cmd = Get-Command $c -ErrorAction SilentlyContinue
        if ($cmd) { return $cmd.Source }
    }
    throw "找不到 $name。请装 Vulkan SDK、设 VULKAN_SDK，或用 -SdkRoot 指定 SDK 根目录。"
}

$glslang = Find-Tool 'glslangValidator.exe'
$vertSrc = Join-Path $here 'UI.vert'
$fragSrc = Join-Path $here 'UI.frag'
$fsaaVSrc = Join-Path $here 'UI_fsaa.vert'
$fsaaFSrc = Join-Path $here 'UI_fsaa.frag'
$vertSpv = Join-Path $here '_tmp_ui.vert.spv'
$fragSpv = Join-Path $here '_tmp_ui.frag.spv'
$fsaaVSpv = Join-Path $here '_tmp_fsaa.vert.spv'
$fsaaFSpv = Join-Path $here '_tmp_fsaa.frag.spv'
$outH    = Join-Path $here 'ui_shaders.h'

& $glslang -V --target-env vulkan1.0 $vertSrc -o $vertSpv
if ($LASTEXITCODE -ne 0) { throw "UI.vert 编译失败" }
& $glslang -V --target-env vulkan1.0 $fragSrc -o $fragSpv
if ($LASTEXITCODE -ne 0) { throw "UI.frag 编译失败" }
& $glslang -V --target-env vulkan1.0 $fsaaVSrc -o $fsaaVSpv
if ($LASTEXITCODE -ne 0) { throw "UI_fsaa.vert 编译失败" }
& $glslang -V --target-env vulkan1.0 $fsaaFSrc -o $fsaaFSpv
if ($LASTEXITCODE -ne 0) { throw "UI_fsaa.frag 编译失败" }

function Emit-Array($spvPath, $name) {
    $bytes = [IO.File]::ReadAllBytes($spvPath)
    $n = $bytes.Length / 4
    $sb = [Text.StringBuilder]::new()
    [void]$sb.AppendLine("static const uint32_t ${name}[] = {")
    for ($i = 0; $i -lt $n; $i++) {
        $w = [BitConverter]::ToUInt32($bytes, $i * 4)
        $line = ('0x{0:x8}, ' -f $w)
        if (($i % 8) -eq 7) { $line += "`n" } else { $line += ' ' }
        [void]$sb.Append($line)
    }
    [void]$sb.AppendLine("")
    [void]$sb.AppendLine("};")
    return $sb.ToString()
}

$hdr = @()
$hdr += '#pragma once'
$hdr += '#include <cstdint>'
$hdr += ''
$hdr += '// 由 src/render/vk/compile_ui_shaders.ps1 从 UI.vert / UI.frag 生成，勿手改。'
$hdr += '// exe 里编的就是这两份数组：改 GLSL 必须重跑脚本，否则改动不生效。'
$hdr += '//'
$hdr += '// push constant 块（两阶段共享，共 128 字节 = Vulkan 保底上限）：'
$hdr += '//   0  vec2  uResolution      8  int   uSDFMode        12 int   uFlags(位打包)'
$hdr += '//   16 vec2  uRectPos         24 vec2  uRectSize       32 f   uRadiusTL'
$hdr += '//   36 uRadiusTR             40 uRadiusBR            44 uRadiusBL'
$hdr += '//   48 uBorderThickness      52 uAAOn                56 uSDFRot'
$hdr += '//   60 float uPageInv[9]     96 f   uTexAAStr         100 f  uFontAAStr'
$hdr += '//   104 f  uClipRadius       108 f  _pad0             112 vec4 uClipRect'
$hdr += ''

$body = $hdr -join "`n"
$body += "`n" + (Emit-Array $vertSpv 'kUI_Vert_SPV')
$body += (Emit-Array $fragSpv 'kUI_Frag_SPV')
$body += (Emit-Array $fsaaVSpv 'kUI_Fsaa_Vert_SPV')
$body += (Emit-Array $fsaaFSpv 'kUI_Fsaa_Frag_SPV')
[IO.File]::WriteAllText($outH, $body, [Text.UTF8Encoding]::new($false))

Remove-Item $vertSpv, $fragSpv, $fsaaVSpv, $fsaaFSpv -ErrorAction SilentlyContinue
Write-Host "已生成 $outH"
