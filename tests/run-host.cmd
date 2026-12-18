@echo off
setlocal
rem Run from an x64 Native Tools Command Prompt for Visual Studio 2022.
where cl >nul 2>nul || exit /b 1
pushd "%~dp0.." || exit /b 1
if not exist build-tests mkdir build-tests
cd build-tests || exit /b 1
set "flags=/nologo /std:c11 /experimental:c11atomics /O2 /D_CRT_SECURE_NO_WARNINGS /I../audio /I../board /I../ui /I../tests/panel_bsp"
set "sources="
call :run audio_guard || goto fail
set "sources=../audio/audio_block.c"
call :run audio_block || goto fail
set "sources=../audio/auto_tempo.c"
call :run auto_tempo || goto fail
set "sources=../audio/audio_block.c ../audio/fx_engine.c"
set "flags=%flags% /DXONE_DUB_DELAY"
call :run dub_delay || goto fail
set "sources=%sources% ../audio/dj_filter.c"
set "flags=%flags% /DXONE_DJ_FILTER"
call :run dj_filter || goto fail
set "sources=%sources% ../audio/beat_roll.c"
set "flags=%flags% /DXONE_BEAT_ROLL"
call :run beat_roll || goto fail
set "sources=%sources% ../audio/stereo_reverb.c"
set "flags=%flags% /DXONE_STEREO_REVERB"
call :run stereo_reverb || goto fail
set "sources=%sources% ../audio/tempo_sync.c ../audio/auto_tempo.c ../ui/filter_panel.c"
set "flags=%flags% /DXONE_PERFORMANCE /DXONE_AUTO_TEMPO"
call :run performance || goto fail
set "flags=%flags% /DXONE_SIGNATURE"
set "sources=../audio/*.c"
call :run signature || goto fail
call :run fx_switch || goto fail
set "reference_flags=%flags%"
set "flags=%flags% /DXONE_DELAY_VOICE"
call :run signature || goto fail
set "flags=%reference_flags%"
set "flags=%flags% /DXONE_CLUB_UI"
call :run grain_fx || goto fail
call :run club_fx || goto fail
call :run series || goto fail
set "flags=%flags% /DXONE_RETURN_TRIMS"
call :run series || goto fail
set "flags=%flags% /DXONE_DELAY_VOICE"
call :run series || goto fail
set "flags=%flags% /DXONE_SERIES_MATCH"
set "production_flags=%flags%"
set "flags=%flags% /DTEST_SERIES_TAP"
call :run series || goto fail
set "flags=%production_flags%"
call :run series_live || goto fail
set "sources=%sources% ../ui/club_panel.c"
call :run club_panel || goto fail
set "flags=%flags% /DTEST_ANALOG_LOOP /DSIGNATURE_BOARD_PROFILE /DVECT_TAB_SRAM"
set "sources=../tests/latency_probe.c"
call :run analog_profile || goto fail
popd
exit /b 0

:run
cl %flags% ../tests/%1_test.c %sources% /Fe:%1_test.exe || exit /b 1
%1_test.exe
exit /b %errorlevel%

:fail
popd
exit /b 1
