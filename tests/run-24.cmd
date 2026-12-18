@echo off
setlocal
rem Run from a Visual Studio x64 Native Tools prompt with Python and NumPy.
where cl >nul 2>nul || exit /b 1
pushd "%~dp0.." || exit /b 1
if not exist build-24 mkdir build-24
set "flags=/nologo /LD /std:c11 /experimental:c11atomics /O2 /I../audio /I../board /DXONE_SIGNATURE /DXONE_CLUB_UI /DXONE_DUB_DELAY /DXONE_DJ_FILTER /DXONE_BEAT_ROLL /DXONE_STEREO_REVERB /DXONE_PERFORMANCE /DXONE_AUTO_TEMPO /DXONE_RETURN_TRIMS /DXONE_DELAY_VOICE"
set "OPENBLAS_NUM_THREADS=1"
if /I not "%~1"=="--calibrate" goto verify
cd build-24 || goto fail
cl %flags% ../tests/series_render.c ../audio/*.c /Fe:raw.dll || goto fail
cd ..
python tests/audit_24.py --calibrate || goto fail
python tests/make_series_trim.py --write || goto fail
:verify
python tests/make_series_trim.py || goto fail
cd build-24 || goto fail
cl %flags% /DXONE_SERIES_MATCH ../tests/series_render.c ../audio/*.c /Fe:current.dll || goto fail
cd ..
python tests/audit_24.py || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
