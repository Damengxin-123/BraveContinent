#Requires -Version 7.4
# 使用 -EngineRoot 指定 UE 安装目录；运行前需准备本地架构试验场地图及测试游戏模式。
# 使用隔离的账号数据库、用户目录、端口及地图验收专用服务器和两个客户端。
param(
    [string]$EngineRoot = $env:UE_ENGINE_ROOT,
    [string]$LegacyFixtureDatabase,
    [string]$ServerExecutable,
    [int]$GamePort = 17912,
    [int]$AccountPort = 17913
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($EngineRoot)) { throw '请通过 -EngineRoot 或环境变量 UE_ENGINE_ROOT 指定 UE 安装目录。' }
$projectRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$projectFile = Join-Path $projectRoot 'BraveContinent.uproject'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $editor)) { throw '找不到 UE 编辑器。' }
if ($ServerExecutable -and !(Test-Path -LiteralPath $ServerExecutable)) { throw '找不到指定的 UE 专用服务器程序。' }
if ($GamePort -eq $AccountPort) { throw '游戏和 HTTP 账号端口应各自独立。' }

$run = 'DedicatedSmoke_' + [Guid]::NewGuid().ToString('N')
$output = Join-Path $projectRoot "Saved\DedicatedSmoke\$run"
New-Item -ItemType Directory -Path $output | Out-Null
$database = Join-Path $output 'accounts.db'
$password = [Guid]::NewGuid().ToString('N')
if ($LegacyFixtureDatabase) {
    $password = $env:LX_DEDICATED_SMOKE_PASSWORD
    if (!$password -or !(Test-Path -LiteralPath $LegacyFixtureDatabase -PathType Leaf)) { throw '旧库夹具和联调账号密码均需提供。' }
    Copy-Item -LiteralPath $LegacyFixtureDatabase -Destination $database
}
$map = '/Game/项目内容/关卡/测试/架构试验场'
$mode = '?game=/Game/项目内容/测试资产/架构测试/系统/测试游戏模式.测试游戏模式_C'
$processes = @{}
Write-Output "验收日志目录 $output"

try {
    $loginUrl = "http://127.0.0.1:$AccountPort"
    foreach ($role in @('Server','A','B')) {
        $testUser = (Join-Path $output $role).Replace('\','/')
        $testLog = Join-Path $output "$role.log"
        $launch = if ($role -eq 'Server' -and $ServerExecutable) { $ServerExecutable } else { $editor }
        $travel = if ($role -eq 'Server') { $map + $mode } else { '/Engine/Maps/Entry' + $mode }
        $arguments = @($travel, '-unattended','-nop4','-nosplash','-nosound','-NoLiveCoding','-nullrhi',
            '-DisablePlugins=ModelContextProtocol,EditorToolset',
            ('-UserDir="' + $testUser + '/"'), ('-abslog="' + $testLog + '"'),
            ('-LxDedicatedSmokeDir="' + $output + '"'), "-LxDedicatedSmokeRole=$role", "-LxDedicatedSmokePort=$GamePort",
            "-LxMenuSavePrefix=$run", '-LxMenuIgnoreLegacy', "-LxPlayerSettingsSlot=${run}_Settings",
            "-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:LoginServerAddress=$loginUrl",
            '-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:bRequireAccountLogin=True',
            "-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:DefaultLevel=$map.架构试验场",
            '-ini:GameUserSettings:[/Script/LxARPG.LxMenuPreferences]:bLANHostingEnabled=False')
        if ($launch -eq $editor) { $arguments = @(('"' + $projectFile + '"')) + $arguments }
        $processEnvironment = @{LX_DEDICATED_SMOKE_PASSWORD = $password}
        if ($role -eq 'Server') {
            $arguments += @('-server', '-LxLocalDedicated', '-MULTIHOME=127.0.0.1', "-port=$GamePort",
                "-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:DedicatedAccountHttpPort=$AccountPort",
                ('-LxAccountDatabase="' + $database + '"'),
                '-ini:Engine:[/Script/NavigationSystem.RecastNavMesh]:RuntimeGeneration=Dynamic')
            if (!$LegacyFixtureDatabase) { $arguments += '-LxSeedAccountSmoke' }
        }
        else { $arguments += '-game' }
        $processes[$role] = Start-Process -FilePath $launch -ArgumentList $arguments -Environment $processEnvironment -WindowStyle Hidden -PassThru
        if ($role -eq 'Server') {
            $deadline = [DateTime]::UtcNow.AddSeconds(80)
            do {
                if ($processes.Server.HasExited) { throw "游戏服务器启动失败，请查看 $testLog" }
                $listening = (Test-Path -LiteralPath $testLog) -and (Select-String -LiteralPath $testLog -SimpleMatch "listening on port $GamePort" -Quiet)
                if ($listening) {
                    try { $listening = (Invoke-RestMethod "$loginUrl/health" -TimeoutSec 2) -eq 'ok' } catch { $listening = $false }
                }
                if (!$listening) { Start-Sleep -Milliseconds 500 }
            } until ($listening -or [DateTime]::UtcNow -ge $deadline)
            if (!$listening) { throw "游戏服务器未开始监听，请查看 $testLog" }
            $tcp = Get-NetTCPConnection -LocalAddress '127.0.0.1' -LocalPort $AccountPort -State Listen | Select-Object -ExpandProperty OwningProcess
            $udp = Get-NetUDPEndpoint -LocalPort $GamePort | Select-Object -ExpandProperty OwningProcess
            if ($processes.Server.Id -notin $tcp -or $processes.Server.Id -notin $udp) {
                throw '账号 HTTP 与游戏 UDP 未由同一个专用服务器进程监听。'
            }
            "同一专用服务器进程 $($processes.Server.Id) 正在监听 HTTP $AccountPort 和 UDP $GamePort。"
        }
    }

    $deadline = [DateTime]::UtcNow.AddSeconds(200)
    do {
        $running = $false
        if ($processes.Server.HasExited) { throw "专用服务器提前退出，请查看 $output" }
        foreach ($role in @('A','B')) {
            $process = $processes[$role]
            if (!$process.HasExited) { $running = $true; continue }
            if ($process.ExitCode -ne 0) { throw "$role 验收失败，退出码 $($process.ExitCode)，请查看 $output" }
        }
        if ($running) { Start-Sleep -Milliseconds 750 }
    } until (!$running -or [DateTime]::UtcNow -ge $deadline)
    if ($running) { throw "三进程验收超时，请查看 $output" }
    foreach ($role in @('A','B')) {
        $result = Select-String -LiteralPath (Join-Path $output "$role.log") -SimpleMatch "LX_DEDICATED_PASS $role"
        if (!$result) { throw "$role 未记录验收通过，请查看 $output" }
        $result.Line
    }
    foreach ($role in @('a','b')) {
        $relogin = Invoke-WebRequest -Uri "$loginUrl/v1/login" -Method Post -ContentType 'text/plain; charset=utf-8' `
            -Body "dedicated-smoke-$role`n$password" -TimeoutSec 5
        $headers = @{Authorization = 'Bearer ' + $relogin.Headers['X-Session-Token'][0]}
        $heartbeat = Invoke-RestMethod -Uri "$loginUrl/v1/heartbeat" -Method Post -Headers $headers -TimeoutSec 5
        $snapshot = Invoke-WebRequest -Uri "$loginUrl/v1/characters" -Headers $headers -TimeoutSec 5
        if (!$heartbeat.online -or $snapshot.Headers['ETag'][0] -ne $relogin.Headers['ETag'][0]) {
            throw "客户端 $role 的心跳或角色档版本不符合原协议。"
        }
        $archive = $snapshot.Content | ConvertFrom-Json
        $character = @($archive.characters)[0]
        if (!$character.dedicatedLocation.bHasLocation -or !$character.dedicatedLocation.levelPath) {
            throw "SQLite 回读缺少客户端 $role 的专用服下线位置。"
        }
    }
    '已重新登录并回读两份带下线位置的角色档。'
    'relogin ok' | Set-Content -LiteralPath (Join-Path $output 'relogin-complete') -Encoding utf8
    if (!$processes.Server.WaitForExit(10000) -or $processes.Server.ExitCode -ne 0) { throw "专用服务器验收失败，请查看 $output" }
    $result = Select-String -LiteralPath (Join-Path $output 'Server.log') -SimpleMatch 'LX_DEDICATED_PASS Server'
    if (!$result) { throw "服务端未记录验收通过，请查看 $output" }
    $result.Line
}
finally {
    foreach ($process in $processes.Values) {
        if (!$process.HasExited) { Stop-Process -Id $process.Id }
    }
}
