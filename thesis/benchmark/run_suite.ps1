<#
  EasyRenderer 基准测试——完整测试套件
  对每项配置重复 N 次并取最小值（干扰只会让耗时变长，不会变短）。

  用法（在仓库根目录执行）：
      & thesis\benchmark\run_suite.ps1
      & thesis\benchmark\run_suite.ps1 -Repeat 3 -Out thesis\benchmark\results.txt
#>
param(
    [int]$Repeat = 5,
    [string]$Out = ""
)

$ErrorActionPreference = "Continue"
$HERE = Split-Path -Parent $MyInvocation.MyCommand.Path
$ROOT = (Resolve-Path (Join-Path $HERE "..\..")).Path
Set-Location $ROOT

$B      = Join-Path $HERE "bench.exe"
$NS     = Join-Path $HERE "bench_nosimd.exe"
$MULTI  = "thesis/benchmark/scenes/multi.txt"
$S50K   = "thesis/benchmark/scenes/scene50k.txt"

foreach ($exe in @($B, $NS)) {
    if (-not (Test-Path $exe)) {
        Write-Output "[ERROR] 找不到 $exe，请先运行 thesis\benchmark\build.bat"
        exit 1
    }
}

$log = New-Object System.Collections.Generic.List[string]

function Emit([string]$line) {
    $log.Add($line)
    Write-Output $line
}

function Bench([string]$exe, [string]$scene, [int]$threads, [int]$frames,
               [int]$mip = 1, [int]$normal = 1, [int]$ao = 1, [int]$gamma = 1,
               [int]$w = 1200, [int]$h = 720) {
    $ms = @()
    for ($k = 0; $k -lt $Repeat; $k++) {
        $r = & $exe --scene $scene --w $w --h $h --frames $frames --threads $threads `
                    --mip $mip --normal $normal --ao $ao --gamma $gamma 2>&1
        if ($r -match "avgMs=([0-9.]+)") { $ms += [double]$Matches[1] }
    }
    if ($ms.Count -eq 0) { return $null }
    $s = $ms | Sort-Object
    return [pscustomobject]@{ Best = $s[0]; Fps = 1000.0 / $s[0]; All = ($ms -join "/") }
}

function Report([string]$tag, [string]$exe, [string]$scene, [int]$threads, [int]$frames,
                [int]$mip = 1, [int]$normal = 1, [int]$ao = 1, [int]$gamma = 1,
                [int]$w = 1200, [int]$h = 720) {
    $o = Bench $exe $scene $threads $frames $mip $normal $ao $gamma $w $h
    if ($null -eq $o) { Emit ("{0}`tFAILED" -f $tag); return }
    $exeName = Split-Path $exe -Leaf
    Emit ("{0}`t{1}`t{2}`t{3}x{4}`tthreads={5}`tbestMs={6:F2}`tfps={7:F2}`truns={8}" -f `
        $tag, (Split-Path $scene -Leaf), $exeName, $w, $h, $threads, $o.Best, $o.Fps, $o.All)
}

Emit "# EasyRenderer 基准测试结果  平台: $env:PROCESSOR_IDENTIFIER  重复次数: $Repeat  取最小值"
Emit ""
Emit "=== A. 各场景帧率（32 线程，1200x720）==="
Report "A1" $B "scenes/scene1.txt" 32 30
Report "A2" $B "scenes/scene2.txt" 32 30
Report "A3" $B "scenes/scene3.txt" 32 30
Report "A4" $B $S50K               32 30
Report "A5" $B $MULTI              32 30
Report "A6" $B "scenes/scene5.txt" 32 10

Emit ""
Emit "=== B. 线程扩展性（场景4，84059 个三角形）==="
foreach ($t in 1, 2, 4, 8, 16, 24, 32) {
    Report ("B{0}" -f $t) $B $MULTI $t $(if ($t -le 2) { 8 } else { 15 })
}

Emit ""
Emit "=== C. 线程扩展性（场景5，421965 个三角形）==="
foreach ($t in 1, 2, 4, 8, 16, 32) {
    Report ("C{0}" -f $t) $B "scenes/scene5.txt" $t $(if ($t -le 2) { 3 } else { 5 })
}

Emit ""
Emit "=== D. SIMD 对照（单线程）==="
Report "D1" $B  $MULTI 1 8
Report "D2" $NS $MULTI 1 8
Report "D3" $B  "scenes/scene5.txt" 1 4
Report "D4" $NS "scenes/scene5.txt" 1 4
Report "D5" $B  $S50K 1 8
Report "D6" $NS $S50K 1 8

Emit ""
Emit "=== E. 渲染特性开销（场景4，32 线程）==="
Report "E0" $B $MULTI 32 20 1 1 1 1
Report "E1" $B $MULTI 32 20 0 1 1 1
Report "E2" $B $MULTI 32 20 1 0 1 1
Report "E3" $B $MULTI 32 20 1 1 0 1
Report "E4" $B $MULTI 32 20 1 1 1 0

Emit ""
Emit "=== F. 分辨率影响（场景4，32 线程）==="
Report "F1" $B $MULTI 32 20 1 1 1 1 800 600
Report "F2" $B $MULTI 32 20 1 1 1 1 1200 720
Report "F3" $B $MULTI 32 20 1 1 1 1 1600 900
Report "F4" $B $MULTI 32 15 1 1 1 1 1920 1080

Emit ""
Emit "ALL DONE"

if ($Out -ne "") {
    $path = if ([System.IO.Path]::IsPathRooted($Out)) { $Out } else { Join-Path $ROOT $Out }
    [System.IO.File]::WriteAllLines($path, $log, (New-Object System.Text.UTF8Encoding($false)))
    Write-Output "结果已写入: $path"
}
