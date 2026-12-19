# 使用独立用户目录、随机存档前缀和开发验收开关，验证真实发现、加入、职业同步及安全退出。
param(
    [string]$EngineRoot = 'I:\TOOL\UE5\UE_5.9\UE_5.9',
    [int]$BasePort = 17877,
    [switch]$Loot,
    [string]$ReloadLootDirectory
)
$ErrorActionPreference = 'Stop'
$reviewProject = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$reviewPrefix = 'LxLANSmoke_BraveReview_' + [Guid]::NewGuid().ToString('N')
$reviewOutput = Join-Path $reviewProject ('Saved\MigrationReview\LAN\' + $reviewPrefix)
if ($ReloadLootDirectory) {
    $reviewOutput = (Resolve-Path -LiteralPath $ReloadLootDirectory).Path
    $reviewPrefix = Split-Path -Path $reviewOutput -Leaf
    if (!$reviewPrefix.StartsWith('LxLANSmoke_') -or !(Test-Path -LiteralPath (Join-Path $reviewOutput 'reload-chest.txt'))) {
        throw '请选择已经完成掉落保存的隔离验收目录。'
    }
    $Loot = $true
}
New-Item -ItemType Directory -Path $reviewOutput -Force | Out-Null
$reviewProcesses = @()
if ($ReloadLootDirectory) { $reviewRoles = @('Host') } else { $reviewRoles = @('Host','Guest') }
foreach ($reviewRole in $reviewRoles) {
    $reviewMap = '/Engine/Maps/Entry?game=/Game/项目内容/测试资产/架构测试/系统/测试游戏模式.测试游戏模式_C'
    $reviewLevel = '/Engine/Maps/Entry.Entry'
    $reviewLog = $reviewRole
    if ($Loot -and $reviewRole -eq 'Host') {
        $reviewMap = $reviewMap.Replace('/Engine/Maps/Entry', '/Game/项目内容/关卡/测试/架构试验场')
        $reviewLevel = '/Game/项目内容/关卡/测试/架构试验场.架构试验场'
    }
    if ($ReloadLootDirectory) { $reviewLog = 'Reload' }
    $reviewPort = $BasePort
    if ($reviewRole -eq 'Guest') { $reviewMap += '?listen'; $reviewPort++ }
    $reviewUser = (Join-Path $reviewOutput $reviewRole).Replace('\','/')
    $reviewArgs = @(
        ('"' + $reviewProject + '\BraveContinent.uproject"'), $reviewMap, ('-port=' + $reviewPort),
        '-game','-unattended','-nop4','-nosplash','-nosound','-NoLiveCoding','-nullrhi','-UTF8Output',
        '-DisablePlugins=ModelContextProtocol,EditorToolset',
        ('-UserDir="' + $reviewUser + '/"'), ('-LxLANSmokeRole=' + $reviewRole),
        ('-LxMenuSavePrefix=' + $reviewPrefix + '_' + $reviewRole), '-LxMenuIgnoreLegacy',
        ('-LxPlayerSettingsSlot=' + $reviewPrefix + '_' + $reviewRole + '_Settings'),
        ('-ini:Game:[/Script/LxARPG.LxGameSettings]:SaveSlotName=' + $reviewPrefix + '_' + $reviewRole + '_Legacy'),
        ('-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:DefaultLevel=' + $reviewLevel),
        '-ini:Game:[/Script/LxARPG.LxMainMenuSettings]:bRequireAccountLogin=False',
        '-ini:GameUserSettings:[/Script/LxARPG.LxMenuPreferences]:bLANHostingEnabled=False',
        ('-abslog="' + $reviewOutput + '\' + $reviewLog + '.log"')
    )
    if ($Loot) { $reviewArgs += @('-LxLootSmoke', ('-LxLootSmokeDir="' + $reviewOutput + '"')) }
    if ($ReloadLootDirectory) { $reviewArgs += '-LxLootSmokeReload' }
    $reviewProcess = Start-Process -FilePath (Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') -ArgumentList $reviewArgs -WindowStyle Hidden -PassThru
    $reviewProcesses += [PSCustomObject]@{Role=$reviewRole;Id=$reviewProcess.Id;Directory=$reviewOutput;SavePrefix=($reviewPrefix+'_'+$reviewRole)}
}
if ($ReloadLootDirectory) { $reviewProcessFile = 'reload-process.json' } else { $reviewProcessFile = 'processes.json' }
$reviewProcesses | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $reviewOutput $reviewProcessFile) -Encoding utf8
$reviewProcesses
