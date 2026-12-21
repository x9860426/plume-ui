#requires -Version 5.1
<#
Plume-UI 骨架规范 · 自检脚本（《UI骨架规范.md》§9 落点）

用途：grep 违规形状，输出「相对路径:行: [规则ID] 原文」清单，并给退出码。
用法（PowerShell 7）：
  pwsh -NoProfile -ExecutionPolicy Bypass -File tools\check_rules.ps1
  pwsh -NoProfile -ExecutionPolicy Bypass -File tools\check_rules.ps1 -SelfTest      # 假违规样例自测
  pwsh -NoProfile -ExecutionPolicy Bypass -File tools\check_rules.ps1 -Rule no-static-var
参数：
  -Root <dir>        项目根（默认：本脚本上级目录）
  -WhitelistFile     白名单文件（默认：tools\check_rules_whitelist.txt）
  -Rule <id...>      只跑指定规则（可多个）
  -SelfTest          跑内置假违规样例，验证每条规则真能报（不扫代码）
退出码：0 = 违规清零（或全部白名单）；1 = 存在未白名单违规；2 = 脚本/白名单/参数错误
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [string]$WhitelistFile = '',
    [switch]$SelfTest,
    [string[]]$Rule = @()
)

$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Root) { $Root = Split-Path -Parent $scriptDir }
$Root = (Resolve-Path -LiteralPath $Root).Path
if (-not $WhitelistFile) { $WhitelistFile = Join-Path $scriptDir 'check_rules_whitelist.txt' }

$MaxLines = 1000

# 系统文件（业务范围扫描时跳过）：src/ui/{win,page,account} 下基础名命中此表的不算业务
$SystemFileRe = '^(RegionSystem|DropdownSystem|LayerStack|SplitterSystem|SliderSystem|TextInputSystem|TouchSystem|WindowButtons|WindowManager|WinControls.*|SandboxSystem|LayerGraphSystem|ImageSystem|KeyRouter|HandlerRegistry|UiFonts|UiHotkeys|UiDialog|UiKernelApi|UiEngineContext|UiTime|StyleTpl|CtlParams|LuaWindowRegistry|ScrollContainerCanvas|SoloSandboxCanvas|UiContext|WinCommon|BusinessCtx|WIVecParams|EditCanvases|WinHandlers|WindowConfig|WindowInstance)$'

$Rules = @(
    [pscustomobject]@{ Id = 'no-scissor';      Scope = 'biz';    Pattern = 'pushScissorRect|pushScissor';                                         Desc = '业务禁止自管裁剪（走 RegionSystem / Area 裁剪）'; Regex = $null }
    [pscustomobject]@{ Id = 'no-scroll-clamp'; Scope = 'biz';    Pattern = 'clamp\s*\(\s*[A-Za-z_>\.\-]*scroll';                                 Desc = '业务禁止自算滚动 clamp（走 RegionSystem）'; Regex = $null }
    [pscustomobject]@{ Id = 'no-key-hook';     Scope = 'biz';    Pattern = 'keyPressed\s*\(';                                                     Desc = '业务禁止散写 keyPressed（走 KeyRouter）'; Regex = $null }
    [pscustomobject]@{ Id = 'no-raw-texture';  Scope = 'biz';    Pattern = 'createTexture\s*\(|stbi_load';                                        Desc = '业务禁止裸解码 / 建纹理（走 g_images）'; Regex = $null }
    [pscustomobject]@{ Id = 'no-if-id';        Scope = 'biz';    Pattern = 'if\s*\(\s*[A-Za-z_][A-Za-z0-9_\.\->]*[iI][dD]\s*(==|!=)\s*"';          Desc = '禁止 if (id == "...") 分派（走注册表 / 配置表）'; Regex = $null }
    [pscustomobject]@{ Id = 'no-static-var';   Scope = 'biz';    Pattern = '(?!)';                                                                Desc = '禁止新增 static 可变状态（挂到 win.getState / 实例）'; Regex = $null; Special = 'static-var' }
    [pscustomobject]@{ Id = 'no-bare-new';     Scope = 'screen'; Pattern = '(?<![\w.>])new\s+[A-Za-z_:]|\bdelete\s*(\[|\w)';                         Desc = 'Space 实例由 ScreenSystem 管理，禁裸 new/delete'; Regex = $null }
    [pscustomobject]@{ Id = 'file-too-long';   Scope = 'uiline'; Pattern = '';                                                                      Desc = '单文件物理行数 > 1000（拆文件或白名单登记）'; Regex = $null }
)
for ($i = 0; $i -lt $Rules.Count; $i++) {
    if ($Rules[$i].Pattern) { $Rules[$i].Regex = [regex]::new($Rules[$i].Pattern) }
}

function Read-Whitelist([string]$Path) {
    $entries = @()
    if (-not (Test-Path -LiteralPath $Path)) { return ,$entries }
    $ln = 0
    foreach ($raw in [System.IO.File]::ReadAllLines($Path, [System.Text.Encoding]::UTF8)) {
        $ln++
        $line = $raw.Trim()
        if (-not $line -or $line.StartsWith('#')) { continue }
        $parts = $line.Split('|')
        if ($parts.Length -lt 3 -or -not $parts[0].Trim() -or -not $parts[1].Trim() -or -not $parts[2].Trim()) {
            throw ("白名单第 {0} 行格式错误（需 规则ID|相对路径|理由，理由必填）: {1}" -f $ln, $line)
        }
        $entries += [pscustomobject]@{ Rule = $parts[0].Trim(); Glob = $parts[1].Trim().Replace('\', '/'); Reason = $parts[2].Trim() }
    }
    return ,$entries
}

function Test-Whitelisted($entries, [string]$ruleId, [string]$rel) {
    foreach ($e in $entries) {
        if ($e.Rule -eq $ruleId -and ($rel -like $e.Glob)) { return $true }
    }
    return $false
}

function Test-Scope([string]$scope, [string]$rel, [string]$baseName) {
    switch ($scope) {
        'biz'    { return (($rel -match '^src/ui/(win|page|screen|account)/') -and ($baseName -notmatch $SystemFileRe)) }
        'screen' { return ($rel -match '^src/ui/screen/') }
        'uiline' { return ($rel -match '^src/ui/') }
    }
    return $false
}

function Test-LineLimit([string[]]$lines, [int]$max) {
    return ($lines.Count -gt $max)
}

# no-static-var 专用行判定（比单条正则严）：抓「static 可变变量」的写法 —
#   行首：带初始化 static T x = ...; / 不带初始化 static T x; / 花括号初始化 static T x{...};
#   同行函数体内（P1 复核补漏）：`Store& store() { static Store s; return s; }` 这类单行函数里的 static
# 不误报：static const / constexpr / inline、静态函数定义、const 函数指针表；
#   模板参数里包着括号（std::function<void(const char*)> g_sink;）先剥模板再判，照样能抓。
function Test-StaticDeclCandidate([string]$cand) {
    $s = $cand
    while ($s -match '<[^<>]*>') { $s = [regex]::Replace($s, '<[^<>]*>', '') }
    $s = $s -replace '\bthread_local\b', ''
    if ($s -match '\(\s*\*\s*const\b') { return $false }                                   # const 函数指针表
    if ($s -match '^\s*static\s+[\w:\s\*&]+\b[A-Za-z_]\w*\s*\(') { return $false }         # 静态函数声明/定义
    return ($s -match '\b[A-Za-z_]\w*\s*(=|;|\{|\[)')                                      # 变量声明符
}
function Test-StaticVarLine([string]$line) {
    $cands = New-Object System.Collections.ArrayList
    if ($line -match '^\s*static\s+(?!const\b|constexpr\b|inline\b)') { [void]$cands.Add($line) }
    # 同行函数体内的 static（前面不是行首；排除注释里的）
    $idx = 0
    while ($true) {
        $m = [regex]::Match($line.Substring($idx), '\bstatic\s+')
        if (-not $m.Success) { break }
        $pos = $idx + $m.Index
        $idx = $pos + 7
        if ($pos -le 0) { continue }
        $pre = $line.Substring(0, $pos)
        if ($pre -match '^\s*$') { continue }      # 行首已在上面处理
        if ($pre -match '//') { continue }         # 注释里的 static 不算
        [void]$cands.Add($line.Substring($pos))
    }
    foreach ($c in $cands) {
        if ($c -match '^\s*static\s+(?!const\b|constexpr\b|inline\b)' -and (Test-StaticDeclCandidate $c)) { return $true }
    }
    return $false
}

# ---------------- 自测：假违规样例 ----------------
if ($SelfTest) {
    $samples = @{
        'no-scissor'      = @{ Bad = 'dev->pushScissorRect(x, y, w, h);';                                             Good = 'RegionHandle h = g_regions.begin(dev, win, req);' }
        'no-scroll-clamp' = @{ Bad = 'scrollY = std::clamp(scrollY + delta, 0.0f, maxY);';                            Good = 'float y = h.scrollY;' }
        'no-key-hook'     = @{ Bad = 'if (in.keyPressed(GLFW_KEY_F4)) { openSettings(); }';                           Good = 'bind({GLFW_KEY_F4, KMOD_NONE, actOpen, KSCOPE_ALL, nullptr, "settings"});' }
        'no-raw-texture'  = @{ Bad = 'uint32_t tex = dev->createTexture(px, w, h);';                                  Good = 'g_images.draw(dev, "ui/a.png", x, y, w, h);' }
        'no-if-id'        = @{ Bad = 'if (wid == "file_menu") closeWindow();';                                         Good = 'const WindowConfig* c = findWindowConfig(id);' }
        'no-static-var'   = @{ Bad = @('    static bool inited = false;', '    static std::string g_renamePath;', '    static bool flag{true};', '    static std::function<void(const char*)> g_sink;', 'Store& store() { static Store s; return s; }', 'int f() { static int hits = 0; return ++hits; }');
                               Good = @('    static const float kPi = 3.14f;', '    static constexpr int kMax = 3;', '    static void padKeys(const PageLayout& L, Rect out[5]) {', '    static void (*const kTable[1])(void*) = { pressA };', '    static inline int helper() { return 1; }', 'int f() { static const int k = 1; return k; }', '// 注释里的 static int x; 不算') }
        'no-bare-new'     = @{ Bad = 'State* s = new State();';                                                       Good = 'ScreenSystem::addSpace(def, area);' }
    }
    $fail = 0
    Write-Host '== 自检：假违规样例（bad 必报 / good 不报） =='
    foreach ($r in $Rules) {
        if ($r.Id -eq 'file-too-long') { continue }
        $s = $samples[$r.Id]
        $bads = @($s.Bad); $goods = @($s.Good)
        $badHit = $true; $goodHit = $false
        foreach ($b in $bads) {
            $hit = if ($r.Special -eq 'static-var') { Test-StaticVarLine $b } else { $r.Regex.IsMatch($b) }
            if (-not $hit) { $badHit = $false }
        }
        foreach ($g in $goods) {
            $hit = if ($r.Special -eq 'static-var') { Test-StaticVarLine $g } else { $r.Regex.IsMatch($g) }
            if ($hit) { $goodHit = $true }
        }
        $ok = ($badHit -and -not $goodHit)
        if ($ok) { Write-Host ("[SELFTEST PASS] {0}" -f $r.Id) }
        else {
            $fail++
            Write-Host ("[SELFTEST FAIL] {0}  badHit={1} goodHit={2}" -f $r.Id, $badHit, $goodHit)
        }
    }
    $under = @(); 1..$MaxLines | ForEach-Object { $under += '// x' }
    $over = @(); 1..($MaxLines + 1) | ForEach-Object { $over += '// x' }
    if ((Test-LineLimit $over $MaxLines) -and -not (Test-LineLimit $under $MaxLines)) { Write-Host '[SELFTEST PASS] file-too-long' }
    else { $fail++; Write-Host '[SELFTEST FAIL] file-too-long' }
    if ($fail -gt 0) { Write-Host ("自测失败 {0} 条" -f $fail); exit 2 }
    Write-Host '自测全过'
    exit 0
}

# ---------------- 主扫描 ----------------
try {
    $whitelist = Read-Whitelist $WhitelistFile
} catch {
    Write-Host ("[脚本错误] {0}" -f $_.Exception.Message)
    exit 2
}

$knownIds = @($Rules | ForEach-Object { $_.Id })
foreach ($e in $whitelist) {
    if ($knownIds -notcontains $e.Rule) {
        Write-Host ("[脚本错误] 白名单规则ID未知: {0}" -f $e.Rule)
        exit 2
    }
}

$active = @($Rules | Where-Object { $Rule.Count -eq 0 -or ($Rule -contains $_.Id) })
if ($Rule.Count -gt 0) {
    foreach ($rid in $Rule) {
        if ($knownIds -notcontains $rid) { Write-Host ("[脚本错误] 未知规则ID: {0}（可用: {1}）" -f $rid, ($knownIds -join ', ')); exit 2 }
    }
}

$srcDir = Join-Path $Root 'src'
if (-not (Test-Path -LiteralPath $srcDir)) { Write-Host ("[脚本错误] 找不到 src 目录: {0}" -f $srcDir); exit 2 }

$files = @(Get-ChildItem -LiteralPath $srcDir -Recurse -File -Include *.cpp,*.h,*.hpp,*.cc,*.inl | Sort-Object FullName)
$prefixLen = $Root.TrimEnd('\').Length + 1

$violations = New-Object System.Collections.ArrayList
$suppressed = 0

foreach ($f in $files) {
    $rel = $f.FullName.Substring($prefixLen).Replace('\', '/')
    $need = $false
    foreach ($r in $active) { if (Test-Scope $r.Scope $rel $f.BaseName) { $need = $true; break } }
    if (-not $need) { continue }

    $lines = [System.IO.File]::ReadAllLines($f.FullName, [System.Text.Encoding]::UTF8)

    foreach ($r in $active) {
        if (-not (Test-Scope $r.Scope $rel $f.BaseName)) { continue }

        if ($r.Id -eq 'file-too-long') {
            if (Test-LineLimit $lines $MaxLines) {
                if (Test-Whitelisted $whitelist $r.Id $rel) { $suppressed++; continue }
                [void]$violations.Add([pscustomobject]@{ Rel = $rel; Line = 1; Rule = $r.Id; Text = ("{0} 行 > 上限 {1}" -f $lines.Count, $MaxLines) })
            }
            continue
        }

        for ($i = 0; $i -lt $lines.Count; $i++) {
            $line = $lines[$i]
            $hit = if ($r.Special -eq 'static-var') { Test-StaticVarLine $line } else { $r.Regex.IsMatch($line) }
            if ($hit) {
                if (Test-Whitelisted $whitelist $r.Id $rel) { $suppressed++; continue }
                $t = $line.Trim()
                if ($t.Length -gt 140) { $t = $t.Substring(0, 140) + '…' }
                [void]$violations.Add([pscustomobject]@{ Rel = $rel; Line = ($i + 1); Rule = $r.Id; Text = $t })
            }
        }
    }
}

Write-Host ("== Plume-UI 自检（《UI骨架规范.md》§9） root={0} 文件={1} ==" -f $Root, $files.Count)
foreach ($v in ($violations | Sort-Object Rel, Line)) {
    Write-Host ("{0}:{1}: [{2}] {3}" -f $v.Rel, $v.Line, $v.Rule, $v.Text)
}

Write-Host '-- 汇总 --'
foreach ($r in $active) {
    $n = @($violations | Where-Object { $_.Rule -eq $r.Id }).Count
    Write-Host ("{0,-16} {1}" -f $r.Id, $n)
}
Write-Host ("合计违规 {0} 条（白名单压掉 {1} 条）" -f $violations.Count, $suppressed)

if ($violations.Count -gt 0) {
    Write-Host 'FAIL：存在未白名单违规（目标：清零，或白名单登记理由）'
    exit 1
}
Write-Host 'PASS：违规清零'
exit 0