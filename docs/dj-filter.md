# Resonant DJ Filter · kart kabulü

11 Aralık 2026 tarihinde STM32F746G-DISCO üzerinde SRAM sürümü doğrulandı. Açılışta FILTER ve KILL-DRY seçilir. CN11’e müzik verip CN10’u dinlerken pad’e dokunun. Parmağı sağa kaydırarak tizleri açın, yukarı kaydırarak cutoff çevresindeki vurguyu ve drive’ı artırın. Parmağı kaldırınca return yumuşakça sessize geçer. INLINE seçilirse parmak kalktığında dry ses geri gelir. DELAY sekmesi 120 BPM, 1/4 nota, feedback %0 preset’ini açar.

Stereo low-pass, her kanalda iki integratörlü bir state-variable filter kullanır. Cutoff 20 Hz–18 kHz arasında logaritmik, pad merkezinde 600 Hz’dir. Q aralığı 0,707–4, giriş drive çarpanı 1–3’tür. Cutoff, damping ve drive katsayıları sample başına one-pole ile yumuşatılır. Dokunma ve routing geçişlerinde ayrı gain ramp uygulanır. FT5336, önceki Discovery projesindeki 480×272 BSP koordinatlarıyla foreground’da 10 ms aralıkla okunur. Girişteki stereo RMS, peak ve CLIP göstergeleri iki sekmede de aktiftir.

## Testler

| Kontrol | Sonuç |
|---|---|
| Filter response | Host testinde 20, 600 ve 18.000 Hz cutoff değerlerinde düşük ve yüksek Q denendi. 2 kHz girişle üç cutoff ayrıca karşılaştırıldı. Tek kanal girişinde diğer kanal sessiz kaldı. |
| Önceki kaynak | H9 çalışma ağacındaki ESP-DSP `dsps_biquad_gen_lpf_f32` ve `dsps_biquad_f32_ansi` fonksiyonları aynı düşük seviyeli PCM ile çalıştırıldı. Üç cutoff ve iki Q sınırındaki altı RMS karşılaştırmasında en büyük fark 0,073 dB oldu. |
| Routing ve Delay | Host testinde dokunma bırakıldığında wet gain sıfıra, INLINE’da dry gain hedefe ulaştı. DELAY sekmesinde test darbesi yalnızca 24.000 frame sonra çıktı. |
| Fiziksel kart | Kullanıcı yeni kaynaktan müzikle sağa kaydırınca tizlerin açıldığını, parmağını kaldırınca kulaklıkta sesin kesildiğini doğruladı. Son SWD okumada 28.450 block, `stream_fault=0`, CFSR=HFSR=0 ve en yüksek 69.997 cycle (yaklaşık 324 µs) görüldü. |

Önceki 2,98 ms analog round-trip sonucu Phase 1 pass-through ölçümüdür. Bu sürümde filter’ın frekansa bağlı faz gecikmesi için ayrıca jack-to-jack ölçüm yapılmadı.

## PC kulaklık çıkışındaki çızırtı

Filter yüklemesinden önce aynı Delay firmware’i, USB bağlantısı, kart gain’i ve CN10 kulaklığıyla her koşulda 8.192 stereo frame alındı. Değerler DC çıkarılmış RMS’tir; bu kısa pencereler mutlak analog gürültü kalibrasyonu değildir.

| CN11 bağlantısı | Sol / sağ RMS (dBFS) | Dinleme |
|---|---:|---|
| PC kulaklık çıkışı, playback durmuş | −59,81 / −59,80 | Sürekli çızırtı |
| CN11 fişi çıkarılmış | −89,46 / −89,49 | Çızırtı kesildi |
| Başka ses kaynağı | −79,06 / −79,01 | Çızırtı kesildi veya belirgin azaldı |

PC bağlantısındaki fazladan gürültü ADC örneklerinde zaten vardı. Takılı PC örneğinde iki kanalın en güçlü FFT bileşeni yaklaşık 16,96 kHz’deydi. İkinci kaynakla yaklaşık 19 dB iyileşme gözlendi. PC çıkış gürültüsünü ve USB–analog ground loop katkısını ayrı ayrı belirlemek için izolasyonlu karşılaştırma gerekir. Bu oturumda codec gain ayarı veya noise gate uygulanarak ölçüm sonucu değiştirilmedi.

## Derleme

README’deki CubeF7 ve ARM toolchain ile proje kökünde çalıştırın.

```powershell
cmake -S . -B build-filter-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_DJ_FILTER=ON"
cmake --build build-filter-ram
python tests/verify_image.py build-filter-ram/xone_dj_filter.elf
./tools/start-sram.ps1 -Serial $serial -Image build-filter-ram/xone_dj_filter.bin
```

Flash image için ayrı bir dizinde `PHASE1_SRAM=OFF` seçilir. Ölçülen SRAM BIN SHA-256 değeri `81FC2EBBE60B8FDF8CAEDF954BB3C5E827F465194E7AA79322451524ED6F67A4`.
