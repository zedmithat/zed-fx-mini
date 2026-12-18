@echo off
setlocal
rem Run from an x64 Native Tools command prompt. Python needs NumPy.
where cl >nul 2>nul || exit /b 1
pushd "%~dp0.." || exit /b 1
if not exist build-series mkdir build-series
set "flags=/nologo /LD /std:c11 /experimental:c11atomics /O2 /I../audio /I../board /DXONE_SIGNATURE /DXONE_CLUB_UI /DXONE_DUB_DELAY /DXONE_DJ_FILTER /DXONE_BEAT_ROLL /DXONE_STEREO_REVERB /DXONE_PERFORMANCE /DXONE_AUTO_TEMPO /DXONE_RETURN_TRIMS /DXONE_DELAY_VOICE"
set "OPENBLAS_NUM_THREADS=1"
python tests/make_series_trim.py || goto fail
cd build-series || goto fail
cl %flags% ../tests/series_render.c ../audio/*.c /Fe:previous.dll || goto fail
cl %flags% /DXONE_SERIES_MATCH ../tests/series_render.c ../audio/*.c /Fe:current.dll || goto fail
cd ..
python tests/audit_series.py || goto fail
python tests/report_series.py || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
