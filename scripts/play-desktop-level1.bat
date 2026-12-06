@echo off
set "DATAPATH=%~1"
if "%DATAPATH%"=="" set "DATAPATH=%USERPROFILE%\Downloads\Fade_to_Black"
cd /d "%~dp0..\build-desktop"
start "" "f2b-remaster.exe" --datapath="%DATAPATH%" --savepath="%~dp0..\saves" --soundfont="%~dp0..\assets\soundfont.sf2" --subtitles --init-state=game --level=0
