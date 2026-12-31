@echo off
rem Starts the game; the first time, unpacks it from a disc image or archive beside this file.
cd /d "%~dp0"
if exist game\code\PRJ_030.rpx goto play
set "IMAGE="
for %%F in (*.wux *.wud *.wua) do if not defined IMAGE set "IMAGE=%%F"
if not defined IMAGE goto nothing
if exist game.part rmdir /s /q game.part
echo Unpacking the game, which takes a few minutes...
wwhd-extract.exe extract "%IMAGE%" game.part
if errorlevel 1 goto failed
if not exist game.part\code\PRJ_030.rpx goto wrong
if exist game rmdir game
move game.part game >nul
if errorlevel 1 goto failed

:play
starfoxzero.exe --game game --save save
exit /b

:nothing
echo Put one of these in this folder, then run play.bat again:
echo   your disc image (.wux or .wud) with its keys: ^<image name^>.key and common.key
echo   a .wua archive
echo   the unpacked game, as a folder named "game" holding code, content and meta
pause
exit /b 1

:wrong
echo That is not Star Fox Zero (USA).
rmdir /s /q game.part
:failed
pause
exit /b 1
