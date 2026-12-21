# ============================================================
# 一键冒烟验收（《待修复.md》长线第 9 条：改完能自动跑一遍，给通过/失败而不是截图）
#
# 查四件事（全部可判真假，不看画面）：
#   1. 产物存在且 exe 时间戳晚于关键源文件（防"编的是旧的"）
#   2. <exe>/engine 内容齐全（blocks/items/icons/textures/models 文件数下限）
#   3. 启动 4 秒后进程还在且 Responding=True
#   4. 启动日志里没有 [E] / error
#
# 用法：powershell -ExecutionPolicy Bypass -File .\verify.ps1
# 退出码：0 = 全过；1 = 有检查项失败（可直接接 CI 或构建脚本）
# ============================================================
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$rel  = Join-Path $root '0-Release'
$exe  = Join-Path $rel 'Plume-UI.exe'
$log  = Join-Path $env:TEMP 'vastbox_verify.log'
$fail = @()

function Check($name, $ok, $detail) {
    if ($ok) { Write-Host ("[PASS] {0} {1}" -f $name, $detail) -ForegroundColor Green }
    else     { Write-Host ("[FAIL] {0} {1}" -f $name, $detail) -ForegroundColor Red; $script:fail += $name }
}

# 1) 产物与新鲜度
if (-not (Test-Path $exe)) { Check '产物存在' $false $exe; Write-Host '先构建：cmake --build 0-Release'; exit 1 }
$exeTime = (Get-Item $exe).LastWriteTime
$newest  = Get-ChildItem (Join-Path $root 'src') -Recurse -Include *.cpp,*.h |
           Sort-Object LastWriteTime -Descending | Select-Object -First 1
Check '产物比源码新' ($exeTime -ge $newest.LastWriteTime) ("exe={0:HH:mm:ss} 最新源码={1:HH:mm:ss}" -f $exeTime, $newest.LastWriteTime)

# 2) 运行目录内容齐全（CMake 的 sync_runtime_engine 是否真的跑了）
$want = @{ 'blocks' = 50; 'items' = 50; 'icons' = 100; 'textures' = 60; 'models' = 50 }
foreach ($k in $want.Keys) {
    $dir = Join-Path $rel "engine\$k"
    $n = if (Test-Path $dir) { (Get-ChildItem $dir -Recurse -File).Count } else { 0 }
    Check "engine/$k" ($n -ge $want[$k]) ("{0} 个（下限 {1}）" -f $n, $want[$k])
}

# 2b) UI 契约数据：种类表 / 示例页 Lua 源与运行目录都在；种类表 order 与 controls 键集合一致、无重复。
$ctrlSrc = Join-Path $root 'assets\ui\controls\controls.lua'
$ctrlRel = Join-Path $rel 'assets\ui\controls\controls.lua'
$pageSrc = Join-Path $root 'assets\ui\pages\float_1.lua'
$pageRel = Join-Path $rel 'assets\ui\pages\float_1.lua'
$ctrlExist = (Test-Path $ctrlSrc) -and (Test-Path $ctrlRel) -and (Test-Path $pageSrc) -and (Test-Path $pageRel)
Check 'UI 契约数据落盘' $ctrlExist 'controls.lua / float_1.lua 源与运行目录均在'
if ($ctrlExist) {
    $ct = Get-Content $ctrlSrc -Raw
    # order 只取 order = { ... } 这一段里的字符串键（params 段里也有大量字符串，不能整文件扫）
    $orderBlock = [regex]::Match($ct, '(?s)order\s*=\s*\{([^}]*)\}').Groups[1].Value
    $orderKeys = [regex]::Matches($orderBlock, '"([a-z_0-9]+)"') | ForEach-Object { $_.Groups[1].Value }
    $ctrlKeys  = [regex]::Matches($ct, '(?m)^\s*([a-z_0-9]+)\s*=\s*\{\s*name') | ForEach-Object { $_.Groups[1].Value }
    $orderDup = ($orderKeys.Count -ne ($orderKeys | Select-Object -Unique).Count)
    $ctrlDup  = ($ctrlKeys.Count  -ne ($ctrlKeys  | Select-Object -Unique).Count)
    $same = (($orderKeys | Sort-Object) -join ',') -eq (($ctrlKeys | Sort-Object) -join ',')
    Check '种类表键一致' ($same -and -not $orderDup -and -not $ctrlDup) ("order={0} controls={1} 重复={2}" -f $orderKeys.Count, $ctrlKeys.Count, ($orderDup -or $ctrlDup))
}

# 3) 启动冒烟
#    用 .NET Process 直起（Start-Process 的 -RedirectStandardOutput 在本机会因
#    环境变量大小写重复 https_proxy/HTTPS_PROXY 抛 ArgumentException）。
Get-Process 'Plume-UI' -ErrorAction SilentlyContinue | Stop-Process -Force
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $exe
$psi.WorkingDirectory = $rel
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true
$proc = [System.Diagnostics.Process]::Start($psi)
$outTask = $proc.StandardOutput.ReadToEndAsync()
$errTask = $proc.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 4
$alive = -not $proc.HasExited
Check '进程存活' $alive '启动 4 秒后仍在运行'
$responding = $false
if ($alive) {
    $responding = (Get-Process -Id $proc.Id).Responding
    Stop-Process -Id $proc.Id -Force
    $null = $proc.WaitForExit(3000)
}
Check '窗口响应' $responding 'Responding=True'

# 4) 日志无错误（错误行以 [E] 开头；warn 不算错）
$text = ''
try { $text = $outTask.GetAwaiter().GetResult() + $errTask.GetAwaiter().GetResult() } catch { }
# 只看真正的错误行：[E][warn] 里的 perf spike 是帧抖动告警，不算错（会偶发，别让它把验收搞成随机红）
$errs = (($text -split "`n") | Where-Object { $_ -match '^\[E\]' -and $_ -notmatch 'perf spike' }).Count
Check '日志无 [E]' ($errs -eq 0) ("错误行 {0}" -f $errs)

# 5) 运行期切后端（GL → VK）真的切过去了
#    等价于 F4「渲染后端」下拉选 Vulkan：快照重建整条链路。判据 = 日志出现
#    「backend switch: OpenGL -> Vulkan」且随后 「backend=Vulkan」。
$psi2 = New-Object System.Diagnostics.ProcessStartInfo
$psi2.FileName = $exe
$psi2.WorkingDirectory = $rel
$psi2.UseShellExecute = $false
$psi2.RedirectStandardOutput = $true
$psi2.RedirectStandardError = $true
$psi2.Arguments = '--gl --backendswitchafter 2'
$proc2 = [System.Diagnostics.Process]::Start($psi2)
$o2 = $proc2.StandardOutput.ReadToEndAsync()
$e2 = $proc2.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 7
if (-not $proc2.HasExited) { Stop-Process -Id $proc2.Id -Force; $null = $proc2.WaitForExit(3000) }
$log2 = ''
try { $log2 = $o2.GetAwaiter().GetResult() + $e2.GetAwaiter().GetResult() } catch { }
$switched = ($log2 -match 'backend switch: OpenGL -> Vulkan') -and ($log2 -match 'backend=Vulkan')
Check '切后端 GL→VK' $switched '快照重建后 backend=Vulkan'

# 6) 世界里切后端不崩（回归：字体指针悬空 → 0xC0000005 @ Font::measureText）
#    这条组合（3D 世界 + 切后端重建）曾必崩，检查项 = 14 秒后进程还在、且没写 crash.log
$crash = Join-Path $rel 'crash.log'
if (Test-Path $crash) { Remove-Item $crash -Force }
$psi3 = New-Object System.Diagnostics.ProcessStartInfo
$psi3.FileName = $exe
$psi3.WorkingDirectory = $rel
$psi3.UseShellExecute = $false
$psi3.RedirectStandardOutput = $true
$psi3.RedirectStandardError = $true
$psi3.Arguments = '--content sandbox --contentafter 2 --backendswitchafter 8'
$proc3 = [System.Diagnostics.Process]::Start($psi3)
$o3 = $proc3.StandardOutput.ReadToEndAsync()
$e3 = $proc3.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 14
$alive3 = -not $proc3.HasExited
if ($alive3) { Stop-Process -Id $proc3.Id -Force; $null = $proc3.WaitForExit(3000) }
$crashed = Test-Path $crash
Check '世界+切后端不崩' ($alive3 -and -not $crashed) ("存活={0} crash.log={1}" -f $alive3, $crashed)

# 7) VU 世界出图（世界已并入 UI 合成：引擎内截图直接拍得到世界底图）
#    判据：截图生成且 >10KB（纯黑/空白图会很小），且日志有「vk world target」。
$vkShot = Join-Path $rel 'shot-vkwcheck.png'
if (Test-Path $vkShot) { Remove-Item $vkShot -Force }
$psi4 = New-Object System.Diagnostics.ProcessStartInfo
$psi4.FileName = $exe
$psi4.WorkingDirectory = $rel
$psi4.UseShellExecute = $false
$psi4.RedirectStandardOutput = $true
$psi4.RedirectStandardError = $true
$psi4.Arguments = '--vk --content sandbox --contentafter 1 --shot vkwcheck --shotdelay 6'
$proc4 = [System.Diagnostics.Process]::Start($psi4)
$o4 = $proc4.StandardOutput.ReadToEndAsync()
$e4 = $proc4.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 12
if (-not $proc4.HasExited) { Stop-Process -Id $proc4.Id -Force; $null = $proc4.WaitForExit(3000) }
$vkLog = ''
try { $vkLog = $o4.GetAwaiter().GetResult() + $e4.GetAwaiter().GetResult() } catch { }
$vkOk = (Test-Path $vkShot) -and ((Get-Item $vkShot).Length -gt 10000) -and
        ($vkLog -match 'vk world target')
Check 'VU 世界出图' $vkOk ("shot-vkwcheck.png 存在且 >10KB，日志含 world target")
if (Test-Path $vkShot) { Remove-Item $vkShot -Force }

# 8) .mod 存档往返自检（VX_MODTEST=1 打开模组页触发；日志 "[moddoc] selftest PASS"）
$mpsi = New-Object System.Diagnostics.ProcessStartInfo
$mpsi.FileName = $exe
$mpsi.WorkingDirectory = $rel
$mpsi.UseShellExecute = $false
$mpsi.RedirectStandardOutput = $true
$mpsi.RedirectStandardError = $true
$mpsi.Arguments = '--open mod_page'
$savedMod = $env:VX_MODTEST
$savedCanvas = $env:VX_CANVASTEST
$env:VX_MODTEST = '1'
$env:VX_CANVASTEST = '1'
$mproc = [System.Diagnostics.Process]::Start($mpsi)
if ($null -eq $savedMod) { Remove-Item Env:VX_MODTEST -ErrorAction SilentlyContinue } else { $env:VX_MODTEST = $savedMod }
if ($null -eq $savedCanvas) { Remove-Item Env:VX_CANVASTEST -ErrorAction SilentlyContinue } else { $env:VX_CANVASTEST = $savedCanvas }
$mo = $mproc.StandardOutput.ReadToEndAsync()
$me = $mproc.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 5
if (-not $mproc.HasExited) { Stop-Process -Id $mproc.Id -Force; $null = $mproc.WaitForExit(3000) }
$mlog = ''
try { $mlog = $mo.GetAwaiter().GetResult() + $me.GetAwaiter().GetResult() } catch { }
Check '.mod 存档往返' ($mlog -match '\[moddoc\] selftest PASS') '存→读→再序列化逐字节一致'
Check '.mod 业务通路' (($mlog -match '\[moddoc\] canvastest PASS') -and
                       (Test-Path (Join-Path $rel 'userdata/mods/canvas.mod'))) 'save/load 真函数往返 + 文件落盘'
$modTmp = Join-Path $rel '_modselftest.mod'
if (Test-Path $modTmp) { Remove-Item $modTmp -Force }

# 9) 运行时页面窗自检（VX_PAGETEST=1：装载页面表 → 解算 → 命中 → 派发 onClick；日志 "[uipage] selftest PASS"）
$upsi = New-Object System.Diagnostics.ProcessStartInfo
$upsi.FileName = $exe
$upsi.WorkingDirectory = $rel
$upsi.UseShellExecute = $false
$upsi.RedirectStandardOutput = $true
$upsi.RedirectStandardError = $true
$upsi.Arguments = '--content sandbox --open mod_page'
$savedPage = $env:VX_PAGETEST
$env:VX_PAGETEST = '1'
$uproc = [System.Diagnostics.Process]::Start($upsi)
if ($null -eq $savedPage) { Remove-Item Env:VX_PAGETEST -ErrorAction SilentlyContinue } else { $env:VX_PAGETEST = $savedPage }
$uo = $uproc.StandardOutput.ReadToEndAsync()
$ue = $uproc.StandardError.ReadToEndAsync()
Start-Sleep -Seconds 8
if (-not $uproc.HasExited) { Stop-Process -Id $uproc.Id -Force; $null = $uproc.WaitForExit(3000) }
$ulog = ''
try { $ulog = $uo.GetAwaiter().GetResult() + $ue.GetAwaiter().GetResult() } catch { }
Check '运行时页面窗' (($ulog -match '\[uipage\] load ok id=float_1 layers=5') -and
                     ($ulog -match '\[uipage\] selftest PASS') -and
                     ($ulog -match '\[uipage\] emit float_1\.use\.click')) '装载/解算/命中/派发全链'

if ($fail.Count -gt 0) {
    Write-Host ("`n失败 {0} 项：{1}" -f $fail.Count, ($fail -join ' / ')) -ForegroundColor Red
    exit 1
}
Write-Host "`n全部通过" -ForegroundColor Green
exit 0
