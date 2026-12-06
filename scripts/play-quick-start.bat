@echo off
set "DATAPATH=%~1"
if "%DATAPATH%"=="" set "DATAPATH=%USERPROFILE%\Downloads\Fade_to_Black"
if exist "%~dp0f2b-remaster.exe" (
    cd /d "%~dp0"
    start "" "f2b-remaster.exe" --datapath="%DATAPATH%" --savepath="%~dp0saves" --soundfont="%~dp0soundfont.sf2" --subtitles --init-state=game --level=0
) else (
    cd /d "%~dp0..\build-desktop"
    start "" "f2b-remaster.exe" --datapath="%DATAPATH%" --savepath="%~dp0..\saves" --soundfont="%~dp0..\assets\soundfont.sf2" --subtitles --init-state=game --level=0
)
