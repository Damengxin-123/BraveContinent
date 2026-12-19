# 仅在回环地址启动本轮专服和客户端。用户数据、日志和同步步骤位于本轮专用目录。
param(
    [string]$EngineRoot = 'I:\TOOL\UE5\UE_5.9\UE_5.9'
)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$uproject = Join-Path $project 'BraveContinent.uproject'
$exe = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$run = [Guid]::NewGuid().ToString('N').ToUpperInvariant()
$directory = Join-Path $project "Saved/Tests/Motion/$run"
New-Item -ItemType Directory -Path $directory -Force | Out-Null
Write-Output $directory
$probe = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback, 0))
try { $port = $probe.Client.LocalEndPoint.Port } finally { $probe.Dispose() }

# 单独启动一端，使用引擎空关卡和引擎默认游戏模式，不载入或保存正式地图。
function Start-MotionCheckProcess([string]$Role) {
    $prefix = "MotionCheck_${run}_$Role"
    $userDir = (Join-Path $directory $Role).Replace('\','/')
    # 两端只读复用引擎已有的项目资产索引，避免在临时用户目录复制大型缓存。
    $cache = (Join-Path $project 'Intermediate').Replace('\','/')
    $log = Join-Path $directory "$Role.log"
    $arguments = @('"' + $uproject + '"')
    if ($Role -eq 'Server') {
        $arguments += @('/Engine/Maps/Entry?game=/Script/Engine.GameModeBase', '-server', "-port=$port")
    } else {
        $arguments += @("127.0.0.1:$port", '-game')
    }
    $arguments += @(
        '-multihome=127.0.0.1','-unattended','-nop4','-nosplash','-nosound','-NoLiveCoding','-nullrhi','-UTF8Output',
        ('-AssetRegistryCacheRootFolder="' + $cache + '/"'), '-NoAssetRegistryCacheWrite',
        '-FORCELOGFLUSH','-NoAutoSave','-NoRestoreOpenAssetTabs','-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        ('-UserDir="' + $userDir + '/"'), ('-LxMenuSavePrefix=' + $prefix), '-LxMenuIgnoreLegacy',
        ('-LxPlayerSettingsSlot=' + $prefix + '_Settings'),
        ('-ini:Game:[/Script/LxARPG.LxGameSettings]:SaveSlotName=' + $prefix + '_Legacy'),
        '-ini:GameUserSettings:[/Script/LxARPG.LxMenuPreferences]:bLANHostingEnabled=False',
        ('-abslog="' + $log + '"'), "-LxMotionRun=$run", '-ExecCmds="Lx.Tests.MotionNetwork"'
    )
    Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
}

$server = $null
$client = $null
try {
    $server = Start-MotionCheckProcess 'Server'
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while (!(Test-Path -LiteralPath (Join-Path $directory 'ready'))) {
        if ($server.WaitForExit(250) -or $watch.Elapsed.TotalSeconds -gt 220.00) { throw '专服未能就绪，请检查 Server.log。' }
    }
    $client = Start-MotionCheckProcess 'Client'
    while (!$client.HasExited -or !$server.HasExited) {
        if (($server.HasExited -and $server.ExitCode -ne 0) -or ($client.HasExited -and $client.ExitCode -ne 0) -or $watch.Elapsed.TotalSeconds -gt 420.00) {
            throw '双进程测试未完成，请检查本轮 Server.log 和 Client.log。'
        }
        if (!$client.HasExited) { $null = $client.WaitForExit(400) }
        elseif (!$server.HasExited) { $null = $server.WaitForExit(400) }
    }
    $results = @{}
    foreach ($role in 'Server','Client') {
        $content = Get-Content -LiteralPath (Join-Path $directory "$role.log") -Raw -Encoding utf8
        if ($content -match 'MOTION_NET_FAIL|LogModelContextProtocol: Error:|Ensure condition failed|Fatal error:|Assertion failed' -or $content -notmatch 'MOTION_NET_PASS') {
            throw "$role 未通过回环联机验证。"
        }
        $items = [regex]::Matches($content, 'MOTION_NET_(?:NEXT|READY) [A-Fa-f0-9-]+(?: \d+\.\d+)?')
        $results[$role] = @($items | ForEach-Object { $_.Value })
        if ($results[$role].Count -ne 2) { throw "$role 动作记录不完整。" }
    }
    if (($results.Server -join ',') -cne ($results.Client -join ',')) { throw '两端动作编号或保持进度不一致。' }
    Write-Output $results.Server
    Write-Output '角色运动联机验收通过。'
} finally {
    # 仅清理本脚本启动的测试进程，不枚举其他编辑器或游戏。
    foreach ($p in @($client, $server)) {
        if ($null -ne $p) {
            if (!$p.HasExited -and !$p.WaitForExit(3000)) { $p.Kill(); $p.WaitForExit() }
            $p.Dispose()
        }
    }
}
