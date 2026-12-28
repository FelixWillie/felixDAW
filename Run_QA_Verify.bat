@echo off
powershell -NoProfile -Command "$exe='D:\Felix_DAW\build\FelixDAW_artefacts\Release\Felix DAW.exe'; $rep='D:\Felix_DAW\build\qa_report.txt'; if(Test-Path $rep){Remove-Item $rep -Force}; $p=Start-Process -FilePath $exe -ArgumentList @('--verify-all','--report='+$rep) -Wait -PassThru; if(Test-Path $rep){Get-Content $rep}; Write-Host ('Exit Code: ' + $p.ExitCode); Pause"
