@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
title 刷 kyleve 新内核（原厂 ramdisk 版）
set IMG=boot_kyleve_stock.img
set PART=/dev/block/mmcblk0p5

if not exist "%IMG%" (
  echo [错误] 当前目录找不到 %IMG%
  echo        请把 Release 下载的 boot_kyleve_stock.img 放到本 bat 同一目录。
  pause
  exit /b 1
)

set ADB=
if exist "%~dp0adb.exe" set ADB=%~dp0adb.exe
if not defined ADB if exist "C:\platform-tools\adb.exe" set ADB=C:\platform-tools\adb.exe
if not defined ADB set ADB=adb

echo.
echo [1/6] 检查 adb
"%ADB%" version >nul 2>nul
if errorlevel 1 (
  echo [错误] 找不到 adb，也不是 C:\platform-tools\adb.exe
  pause
  exit /b 1
)

echo.
echo [2/6] 等手机（TWRP 已启动、数据线已插好）
:waitdev
"%ADB%" devices > "%TEMP%\kv_dev.txt" 2>nul
set FOUND=0
for /f "skip=1 tokens=2" %%s in ('type "%TEMP%\kv_dev.txt"') do (
  if /i "%%s"=="recovery" set FOUND=1
  if /i "%%s"=="device" set FOUND=1
)
if "%FOUND%"=="0" (
  ping -n 2 127.0.0.1 >nul
  goto waitdev
)
echo     设备已识别。

echo.
echo [3/6] 推送到手机 /tmp
"%ADB%" push "%IMG%" /tmp/boot.img
if errorlevel 1 (
  echo [错误] push 失败
  pause
  exit /b 1
)

echo.
echo [4/6] 校验 md5（手机端 vs 电脑端）
"%ADB%" shell md5sum /tmp/boot.img > "%TEMP%\kv_rm.txt" 2>nul
set RM=
for /f "tokens=1" %%a in ('type "%TEMP%\kv_rm.txt"') do if not defined RM set RM=%%a
certutil -hashfile "%IMG%" MD5 > "%TEMP%\kv_lm.txt" 2>nul
set LM=
for /f "skip=1 tokens=1" %%a in ('type "%TEMP%\kv_lm.txt"') do if not defined LM set LM=%%a
echo     手机: !RM!
echo     电脑: !LM!
if /i not "!RM!"=="!LM!" (
  echo [错误] md5 不一致，镜像可能损坏，已中止。
  pause
  exit /b 1
)
echo     md5 一致。

echo.
echo [5/6] 写入 boot 分区（KERNEL = %PART%）
"%ADB%" shell dd if=/tmp/boot.img of=%PART% bs=4096
if errorlevel 1 (
  echo [错误] dd 失败
  pause
  exit /b 1
)
"%ADB%" shell sync
echo     写入完成。

echo.
echo [6/6] 清理临时文件
"%ADB%" shell rm -f /tmp/boot.img

echo.
echo 全部完成。现在可以重启：
echo   - 验证新内核：直接重启进系统（系统仍是官方 4.1.2）
echo   - 想回官方内核：Odin 刷官方包即可
echo.
pause
