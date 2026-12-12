# Beat Repeat / Roll

Kart ROLL, 120 BPM ve KILL-DRY ile açılır. CN11’e ritimli bir kaynak bağlayın. Vuruştan hemen sonra pad’e dokunduğunuzda dokunmadan önceki ses bölümü CN10’da tekrarlanır. Süreyi yatay, high-pass miktarını dikey hareketle değiştirin. INLINE seçildiğinde parmağı kaldırmak dry sesi geri getirir. FILTER ve DELAY üst sekmelerde kullanılabilir.

| Pad bölgesi, soldan sağa | Nota | 120 BPM’de süre |
|---|---|---|
| İlk beşte bir | 1/4 | 500 ms |
| İkinci | 1/8 | 250 ms |
| Üçüncü | 1/16 | 125 ms |
| Dördüncü | 1/32 | 62,5 ms |
| Son | 1/64 | 31,25 ms |

## Uygulama

Sekiz efektli sürümde ROLL, Bank A’dadır. Seçildiğinde SDRAM havuzunda 96.000 stereo PCM16 frame kullanır. Parmağı koyunca veya HOLD açılınca yazma durur. Okuma son nota süresi kadar geriden başlar. X veya BPM değiştiğinde başlangıç noktası korunur. Uzatılan pencere sabit halkadaki sonraki adreslerden okur. Henüz kaydedilmemiş adresler sessizdir. Her turun son 128 örneği başlangıcın hemen öncesindeki sesle çapraz karışır. Tetik ve bırakma rampaları 96 örnektir. Y, stereo SVF high-pass frekansını logaritmik olarak 60 Hz ile 2.500 Hz arasında ayarlar. Bırakma tamamlanınca yeni ses kaydı sürer. Üst şeritte etkin bölüm ve LOCKED görünür.

## Doğrulama · 11 Aralık 2026

- **Kart üzerinde:** CN11 kaynak ve CN10 kulaklıkla kullanıcı yatay hareketin tekrarı hızlandırdığını ve parmağı bırakınca return’ün sustuğunu duydu. Dinleme sonrası SWD okumasında 36.092 block, `stream_fault=0`, `CFSR=HFSR=0` görüldü. Kaydedilen en uzun block işlem süresi 93.370 cycle, yaklaşık 432 µs oldu. Firmware’in DMA geç kalma sınırı 144.000 cycle’dır. Önceki 2,98 ms analog round-trip ölçümü Phase 1 pass-through içindir.
- **Host üzerinde:** 60, 120 ve 180 BPM’de dört bölümün stereo PCM sırası, ring sarımı, uzun basış, yeniden yakalama, boş başlangıç geçmişi, release, INLINE ve 80 Hz girişte high-pass zayıflaması test edildi. Önceki Filter ve Delay host testleri de geçti.
- **Önceki uygulama:** OpenAV `examples/loopa/loopa.c` içindeki playback kodu, aynı 6.000 frame PCM girdisi ve unity gain ile host üzerinde karşılaştırıldı. Üç turda geçiş rampaları dışındaki 17.600 örnek eşleşti. Eski kayıt kodu son frame’den sonra bir boş slot daha oynatıyordu. Karşılaştırmada bu slot ayrıca kontrol edildi. Roll her turu tam nota süresinde bitirir.
- Dikey high-pass hareketinin dinleme kabulü ve bu firmware ile yeni bir analog round-trip ölçümü yapılmadı.

## Derleme

README’deki ARM toolchain ve CubeF7 ortamını hazırladıktan sonra proje kökünde çalıştırın.

```powershell
cmake -S . -B build-roll-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_BEAT_ROLL=ON"
cmake --build build-roll-ram
python tests/verify_image.py build-roll-ram/xone_beat_roll.elf
./tools/start-sram.ps1 -Serial $serial -Image build-roll-ram/xone_beat_roll.bin
```

Visual Studio x64 Native Tools Command Prompt içinde host testini çalıştırın.

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_DJ_FILTER /DXONE_BEAT_ROLL /Iaudio audio\audio_block.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c tests\beat_roll_test.c /Fobuild-host\ /Febuild-host\roll_test.exe
build-host\roll_test.exe
```

Kartta denenen SRAM BIN SHA-256 değeri `64DDF06BA591FA6FEE880786F86343EAF844F1BB8F400F0C4E112F1FD0D74A8C`.
