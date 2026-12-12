# Stereo Reverb

Dört efektli sürüm REVERB ve KILL-DRY ile açılır. CN11’e müzik verin. Pad’e dokununca reverb’e ses girer. Parmağınızı kaldırınca giriş 128 frame boyunca kapanır ve mevcut kuyruk doğal olarak söner. KILL-DRY modunda CN10 yalnızca wet sinyali verir. INLINE modunda dry ses de duyulur. Başka bir efekt sekmesine geçince reverb dönüşü 128 frame içinde söner.

| Kontrol | Davranış |
|---|---|
| X, soldan sağa | Nominal decay 0,35 saniyeden 5 saniyeye çıkar. |
| Y, aşağıdan yukarı | Damping artar ve kuyruktaki tizler daha hızlı söner. |
| High-pass | Stereo girişte sabit 150 Hz. |
| FILTER, DELAY, ROLL | Aynı firmware içinde önceki üç efekti seçer. |

## DSP ve bellek

Her giriş kanalında seri iki Schroeder all-pass diffuser bulunur. Ardından dört delay hattını normalize Hadamard matrisiyle bağlayan stereo feedback delay network gelir. Her hattın feedback katsayısı kendi uzunluğundan ve seçilen decay süresinden hesaplanır. Damping ve feedback katsayıları sample başına yumuşatılır. KILL-DRY’da doğrudan giriş kopyası eklenmez. INLINE’da tam dry ve yarım wet toplanıp soft limiter’a gönderilir.

48 kHz’de delay hatları için toplam 42.400 byte statik float bellek ayrılır. ELF içinde `reverb_memory` adresi `0xC01F7420` ve bölümü `.sdram_bss` olur. Dört efektli sürümde MPU region 2 yalnızca CPU’nun kullandığı üst 7 MiB SDRAM’ı write-back cacheable yapar. Alttaki 1 MiB içindeki framebuffer ve SDRAM probe ile dahili SRAM’daki SAI DMA ring’leri non-cacheable kalır. Init ve efekt değişiminde hat geçerliliği sayaçla yönetilir.

## Doğrulama

Kullanıcı karttaki Reverb dinleme adımını tamamladığını bildirdi. Damping’in tüm aralığına ilişkin ayrı bir dinleme sonucu verilmedi.

- Host testi stereo impulse, dry sızıntısı, iki decay ucu, iki damping ucu, 150 Hz high-pass impulse response, bırakma sonrası kuyruk, efekt değişimi ve INLINE dry dönüşünü kapsar. Sol ve sağ girişe ayrı ayrı verilen impulse için ilk wet örnek sırasıyla 1.500 ve 2.308 frame sonra geldi. Bunlar reverb’ün tasarlanan ilk yansımalarıdır. Önceki 2,98 ms analog round-trip ölçümü Phase 1 pass-through’a aittir.
- Önceki OpenAV Loopa projesindeki Faust `oav_reverb.h` incelendi. All-pass katsayısı 0,6 ve decay hesabı korundu. Kartta dört tank uzunluğu önceki dallardan dörtte bir ölçekle alındı. Aynı 48 kHz sol kanal impulse ile iki sürümün 0,5–2 saniye arası stereo enerjisi, ilk 0,5 saniyeye oranlandı. 0,35 saniye ayarında oran iki sürümde de 0,000001’in altındaydı. 5 saniye ayarında önceki sürümde %5,01 ve bu sürümde %14,65 ölçüldü. Karşılaştırma iki ayarı ve tek giriş kanalını kapsar.
- Aynı dört efektli engine’de ilgili modu seçerek önceki Delay, Filter ve Roll host testleri de çalıştırıldı. 25 delay zamanlaması, stereo filter response, 12 tempo/bölüm roll kombinasyonu ve routing kontrolleri geçti.
- Karttaki SRAM BIN SHA-256 değeri `690679494652DB2EF53269D04A530668B769ED00F81E2230B33BA6363A5AFAEA`.
- Kart üzerindeki iki SWD okuması arasında sayaç 4.985’ten 76.764 block’a ilerledi. Son okumada `stream_fault=0`, `CFSR=HFSR=0` ve en uzun DSP süresi 104.323 cycle (483 µs) görüldü. DMA süre sınırı 144.000 cycle’dır.

## Derleme

README’deki CubeF7 ve ARM toolchain ortamında proje kökünden çalıştırın.

```powershell
cmake -S . -B build-reverb-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_STEREO_REVERB=ON"
cmake --build build-reverb-ram
python tests/verify_image.py build-reverb-ram/xone_stereo_reverb.elf
./tools/start-sram.ps1 -Serial $serial -Image build-reverb-ram/xone_stereo_reverb.bin
```

Visual Studio x64 Native Tools Command Prompt içinde host testini çalıştırın.

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio audio\audio_block.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c tests\stereo_reverb_test.c /Fobuild-host\ /Febuild-host\stereo_reverb_test.exe
build-host\stereo_reverb_test.exe
```
