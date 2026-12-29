# Builds the plugin and runs the tests that need no running game.
# Needs build\testraces with egyptian.s4race and a CustomRaces.ini with "Player2=egyptian" below [Races].
param([string]$Game = "C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\thesettlers4")
& "$PSScriptRoot\build.cmd" | Select-String "error|warning C"
if ($LASTEXITCODE -ne 0) { "BUILD FAILED"; exit 1 }
& "$PSScriptRoot\build\hook_test.exe" "$Game\S4_Main.exe" "$Game\Gfx" "$PSScriptRoot\build\testraces" |
    Out-File -Encoding utf8 "$PSScriptRoot\build\hook_test.log"
$testResult = $LASTEXITCODE
"test exit $testResult"
Select-String -Path "$PSScriptRoot\build\hook_test.log" -Pattern "^FAIL|failure\(s\)" | ForEach-Object Line
exit $testResult
