@echo off
rem Venom Studio: build, upload and terminal for Venom32. Double-click to start.
where pythonw >nul 2>nul && (start "" pythonw "%~dp0tools\venomstudio.py" & exit /b)
where py >nul 2>nul && (start "" py -3 "%~dp0tools\venomstudio.py" & exit /b)
python "%~dp0tools\venomstudio.py"
