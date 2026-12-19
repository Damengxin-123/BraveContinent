# 使用 UE 官方自动化测试验证角色系统，不修改正式关卡。
param(
    # 本机虚幻引擎根目录，可在其他电脑上显式传入。
    [string]$EngineRoot = 'I:\TOOL\UE5\UE_5.9\UE_5.9',
    # 已经完成编译时跳过重复构建。
    [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$projectFile = Join-Path $projectRoot 'BraveContinent.uproject'
$editorFile = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editorFile)) { throw '找不到指定虚幻引擎。' }
if (-not $SkipBuild) {
    & (Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat') BraveContinentEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE -ne 0) { throw '角色系统编译失败。' }
}
$reportPath = Join-Path $projectRoot 'Saved\AutomationCharacter'
$resultFile = Join-Path $projectRoot 'Saved\Logs\CharacterSystemTests.result.json'
$logFile = Join-Path $projectRoot 'Saved\Logs\CharacterSystemTests.log'
$arguments = @('"' + $projectFile + '"', '-AgentMode', '-nullrhi',
    '-ExecCmds="Automation RunTests BraveContinent.CharacterSystem; Quit"',
    '-TestExit="Automation Test Queue Empty"',
    ('-ReportExportPath="' + $reportPath + '"'), ('-ResultFile="' + $resultFile + '"'),
    ('-abslog="' + $logFile + '"'), '-ExitTimeout=180', '-NoProgressTimeout=90')
$testProcess = Start-Process -FilePath $editorFile -ArgumentList $arguments -WindowStyle Hidden -PassThru
$deadline = [DateTime]::UtcNow.AddSeconds(240)
while (-not $testProcess.WaitForExit(1000)) {
    if ([DateTime]::UtcNow -gt $deadline) {
        & taskkill.exe /PID $testProcess.Id /T /F
        throw '角色系统测试超过外层时限。'
    }
}
if ($testProcess.ExitCode -ne 0) { throw "角色系统测试失败，退出码 $($testProcess.ExitCode)，请查看 $logFile" }
$report = Get-Content -LiteralPath (Join-Path $reportPath 'index.json') -Raw | ConvertFrom-Json
if ($report.failed -ne 0 -or $report.succeeded -ne 2) { throw '自动化报告没有确认两组测试全部通过。' }
$report.tests | Select-Object fullTestPath, state | Format-Table
Write-Output "测试报告：$reportPath"
