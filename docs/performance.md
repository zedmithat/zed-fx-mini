# TAP, HOLD ve dört efektli X-Y pad

Cihaz 120 BPM, REVERB, KILL-DRY ve HOLD kapalı olarak başlar. İkinci satırdaki TAP’e çeyrek nota vuruşlarında dokunun. İkinci geçerli dokunuşla BPM güncellenir. Son dört geçerli aralığın ortalaması el zamanlamasındaki küçük farkları azaltır. Yaklaşık bir saniyeden uzun aradan sonra ilk dokunuş yeni diziyi başlatır. Tempo aralığı 60–180 BPM’dir.

**HOLD** düğmesini açın, ardından pad’e dokunup bırakın. Crosshair son konumda kalır. TAP ve routing düğmeleri bu konumu korur. HOLD’u kapatmak pad’i bırakmakla aynı sonucu verir. Başka bir efekt seçmek latch’i temizler.

| Efekt | X | Y | Pad bırakılınca, HOLD kapalı |
|---|---|---|---|
| DELAY | 1/8, 3/16, 1/4, 1/2, 1/1 | Feedback ve feedback filtresi | Yeni giriş kapanır, mevcut tekrarlar söner |
| FILTER | Logaritmik cutoff | Resonance ve drive | Wet çıkış söner |
| ROLL | 1/2, 1/4, 1/8, 1/16 | High-pass | Yakalanan bölümün tekrarı durur |
| REVERB | Decay | Damping | Yeni giriş kapanır, kuyruk söner |

Delay sekmesinde ses göndermek için pad’e basın. Sürekli send için HOLD’u açın. Delay ve Roll, TAP ile değiştirilen aynı quarter-note tempo değerini kullanır. Roll pad’e dokunma anındaki geçmişi yakalar. Vuruş başlangıcına otomatik hizalama uygulanmaz.

## Clock bağlantısı

`audio/tempo_sync.h` HAL’den bağımsızdır. Gelecekteki UART sürücüsü, alınan her clock byte’ını mikro­saniye zaman damgasıyla foreground’a aktarabilir. Foreground `tempo_sync_midi_byte` çağrısından değişiklik bildirimi aldığında TAP yolundaki gibi `fx_engine_set_bpm` çağırır. Her 24 adet 0xF8 aralığında bir tempo hesaplanır. Fiziksel DIN girişi bu sürümde bağlanmadı.

## Derleme ve doğrulama

README’deki ARM toolchain ortamında SRAM sürümünü derleyin.

```powershell
cmake -S . -B build-performance-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_PERFORMANCE=ON"
cmake --build build-performance-ram
python tests/verify_image.py build-performance-ram/xone_performance.elf
./tools/start-sram.ps1 -Serial $serial -Image build-performance-ram/xone_performance.bin
```

Visual Studio x64 Native Tools Command Prompt içinde gerçek UI event işleyicisini ve DSP’yi birlikte test edin. Host ortamı dokunma ve LCD sürücülerini taklit eder.

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_PERFORMANCE /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio /Iui /Itests\panel_bsp audio\audio_block.c audio\tempo_sync.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c ui\filter_panel.c tests\performance_test.c /Fobuild-host\ /Febuild-host\performance_test.exe
build-host\performance_test.exe
```

- Simüle edilen TAP ile 100 BPM’de çeyrek nota Delay 28.800 frame, noktalı sekizlik Delay 21.600 frame ve onaltılık Roll 7.200 frame ölçüldü. HOLD, bırakma, yeni efekt seçme, clock sayacının taşması ve MIDI clock byte dizisi denendi.
- Önceki dört DSP test kümesi ilgili mod seçilerek çalıştırıldı. Delay’in önceki sabit send davranışıyla karşılaştırmada pad açık tutuldu ve giriş rampasının tamamlanması beklendi. H9 zaman dönüştürücüsü ile aynı beş tempo ve beş bölümde karşılaştırılan 25 echo sonucu 1 ms gösterim çözünürlüğünde eşleşti.
- Kartta yükleme adresi `0x20010400`. SRAM BIN SHA-256 değeri `AA15B317F3EBC50E4F9D38506EDE3ECBA4D4B9EC5AC9557F812D2CE407405BD4`. Daha önce ölçülen 2,98 ms analog round-trip Phase 1 pass-through’a aittir.
- Kart üzerindeki iki SWD okumasında tempo 120,00 BPM’den 127,66 BPM’e değişti. Son okumada 84.891 block, `stream_fault=0`, `CFSR=HFSR=0` ve en yüksek DSP süresi 110.708 cycle (513 µs) kaydedildi. DMA süre sınırı 144.000 cycle’dır.
- Flash sürümü `build-performance-flash` dizininde `PHASE1_SRAM=OFF` ile derlendi ve ELF denetimini geçti. Flash BIN SHA-256 değeri `69619C754A9483ADAA780D59BDB846A14E6579FB7E087C87B97235C275131C39`. Donanım ölçümü SRAM sürümüne aittir.
