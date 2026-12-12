# Dub Tape Delay · ilk dinleme sürümü

Kart açıldığında **120 BPM, 1/4 nota, feedback %0, Kill-Dry** seçilir. Bu SRAM sürümünde efekt sürekli aktiftir. LCD üzerindeki L/R meter giriş seviyesini gösterir. Xone send çıkışını CN11’e, CN10’u return girişine bağlayın. Kısa bir kick gönderip yalnızca return kanalını CUE ile dinlediğinizde yarım saniye sonra tek vuruş duyulmalıdır.

## Sinyal yolu

Stereo ring, external SDRAM’de 192.001 frame tutar. En uzun süre 60 BPM’de bir tam nota, yani 4 saniyedir. Her kanalın feedback hattında high-pass, low-pass ve yumuşak saturation vardır. İlk tekrar input sample’ını korur ve Phase 1 çıkış limiter’ından geçer. Peak ve RMS ölçümü efekt öncesinden alınır.

`fx_engine_init` ses başlamadan çağrılır. Foreground, `fx_engine_set_bpm`, `fx_engine_set_xy` ve `fx_engine_set_inline` ile kontrol verir. Audio callback, `fx_engine_process_block` üzerinden parametreleri block başına okur. X değeri sırasıyla 1/8, 3/16 (dotted 1/8), 1/4, 1/2 ve 1/1 seçer. Y arttıkça feedback %86’ya kadar yükselir ve tekrarların tonu koyulaşır. Tap değişiminde iki okuma noktası arasında 480 frame crossfade yapılır. Feedback ve dry gain sample başına yumuşatılır. Inline modu %50 dry ve %50 wet kullanır. Bu kontrollerin dokunmatik arayüzü sonraki aşamaya aittir.

## Derleme ve test

Ana README’deki ARM toolchain ve `CUBE_F7_ROOT` ayarlarını kullanarak PowerShell’de çalıştırın.

```powershell
cmake -S . -B build-delay-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_DUB_DELAY=ON"
cmake --build build-delay-ram
python tests/verify_image.py build-delay-ram/xone_dub_delay.elf
./tools/start-sram.ps1 -Serial $serial -Image build-delay-ram/xone_dub_delay.bin
```

Flash için ayrı bir build dizininde `PHASE1_SRAM=OFF` seçilir. Host testini C11 destekli bir compiler ile çalıştırabilirsiniz.

```sh
cc -std=c11 -O2 -Iaudio audio/fx_engine.c audio/audio_block.c tests/dub_delay_test.c -lm -o build-host/dub_delay_test
./build-host/dub_delay_test
```

## Doğrulama · 11 Aralık 2026

| Kontrol | Sonuç |
|---|---|
| Impulse testi | 60, 90, 120, 137 ve 180 BPM’in her birinde beş nota bölümü denendi. İki kanalda ilk tekrar beklenen sample’da çıktı. Feedback %0 iken önceki örnekler ve ikinci tekrar konumu sessizdi. Test ring sınırından geçti. |
| Önceki projeyle karşılaştırma | Aynı 25 impulse süresi, H9 projesindeki `parameter_graphs.h::timeMs` hesabının 1 ms gösterim çözünürlüğünde eşleşti. OpenAV loopa örneğindeki sample başına 0,001 one-pole feedback yumuşatması temel alındı. |
| Routing ve headroom | Host testlerinde feedback açılınca daha zayıf ikinci tekrar alındı. Inline modu %50 dry seviyesine oturdu ve Kill-Dry’a dönüşte dry sıfıra indi. Phase 1’in 65.536 PCM değeriyle limiter ve meter regresyonu geçti. |
| ARM image | SRAM ve flash ELF/BIN derlendi. Her BIN 38.760 byte. `delay_line` adresi 0xC0080400. Image doğrulaması DMA ring’lerini, vector table’ı, stack sınırını ve heap allocator sembollerini denetledi. |
| Fiziksel kart | SRAM’e yükleme ve read-back geçti. İlk üç okumada `processed_blocks` 1030, 1838 ve 2650 oldu. Ring birden fazla tur attıktan sonra sayaç 69.448’e ulaştı. `stream_fault`, CFSR ve HFSR sıfırdı. Gözlenen en yüksek block işleme süresi 48.040 cycle, 216 MHz’de yaklaşık 222 µs. |
| İşitsel kabul | Kullanıcı CN10/return çıkışında yalnızca gecikmiş tek vuruş duyduğunu doğruladı. Açılış preset’i tek tekrar ve Kill-Dry dinleme testini geçti. |

500 ms değeri effect süresidir. Önceki 2,98 ms analog loopback ölçümü Phase 1 pass-through’a aittir. Bu sürümün jack-to-jack impulse süresi ayrıca ölçülmedi.
