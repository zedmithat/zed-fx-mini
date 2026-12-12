# Phase 1 kabul kaydı · 11 Aralık 2026

## Doğrulanan kapsam

| Kontrol | Sonuç |
|---|---|
| ARM cross-build | GNU Arm GCC 13.3.1 + CMake/Ninja, STM32CubeF7 1.17.4. Flash ve SRAM ELF/BIN üretildi. Her BIN 37.708 byte |
| Image testi | İki image için vector table, Thumb handler adresleri, stack aralığı, her biri 512-byte iki DMA ring, framebuffer, NOLOAD bölümleri ve image uzunluğu geçti. Link edilen sembollerde heap allocator bulunmadı |
| Host PCM testi | 65.536 farklı 16-bit giriş değeri, sağ ve sol kanallarda ters sırayla uygulandı. Unity aralığı bit-exact, soft knee monoton, tanh referansından sapma 135 PCM count altında. Peak, kareler toplamı, frame sayısı ve tek kanal DC testi geçti |
| Fiziksel kart | ST-LINK/SWD ile SRAM BIN 0x20010400 adresine yazıldı, read-back doğrulandı. Hedef gerilimi 3,23 V. Kullanıcı LCD’de LINE INPUT ve L/R göstergelerini doğruladı |
| Board init | `board_stage=5`. 216 MHz clock kontrolü, FMC refresh register kontrolü, 256-word SDRAM test deseni ve LTDC init tamamlandı |
| Codec ve SAI | `live=1` ile block işlenmesi WM8994 ID ve startup read-back kontrollerinin geçtiğini gösterir. SAI2 A ve B frame register’ları 0x00051F3F, slot register’ları 0x00050340 okundu |
| Runtime | Üç HOTPLUG okumasında core running, VTOR=0x20010400, CFSR=HFSR=0 ve LTDC_ISR=0. `stream_fault=0`. Ölçülen en yüksek block işlem maliyeti 2795 cycle, 216 MHz’de 12,94 µs |
| Analog giriş | CN11'e ses bağlıyken iki kanalda sinyal ölçüldü. Mutlak analog gain, CLIP eşiği ve gürültü için kalibre edilmiş bench ölçümü bekleniyor |
| Analog çıkış | Kullanıcı CN10'dan ses duyduğunu doğruladı. Böylece CN11 → CN10 pass-through işitsel olarak doğrulandı. |
| Analog round-trip latency | CN10–CN11 stereo kabloyla sekiz geçerli ölçümün tamamı 143 frame, yaklaşık 2,98 ms. Phase 1 için 5 ms hedefi geçti. |

### Analog loopback ölçümü

Kartın CN10 çıkışı kısa stereo AUX kablosuyla CN11'e bağlandı. SRAM test sürümü üretimdeki RX/TX ring’lerini, callback’leri, codec ayarlarını ve block işlemcisini kullandı. Aynı callback içinde giriş ölçümü alındı, TX’e 63 chip uzunluğunda bipolar bir test dizisi yazıldı. Her chip iki frame sürdü. Gönderilen örnek ile geri dönen iki ADC kanalı aynı callback zaman çizelgesinde kaydedildi. Cross-correlation tepesinin konumu, TX ring’deki bekleme ile DAC ve ADC’nin toplam gecikmesini içerir. Bu yöntem Xone:96’nın harici sinyal yolunu ölçüm dışında bırakır.

| DMA block içindeki başlangıç fazı (frame) | Sol (frame) | Sağ (frame) |
|---:|---:|---:|
| 0 | 143 | 143 |
| 17 | 143 | 143 |
| 37 | 143 | 143 |
| 63 | 143 | 143 |

Her kanal için dört ölçümde normalize korelasyon 0,899 oldu. İlk gürültü kaydı kalite kontrolünü geçmedi ve sonuçlara alınmadı. Geçerli kayıtta sol ve sağ marker kendi kanalında döndü, clipping veya stream fault görülmedi. PLL oranlarından hesaplanan 47.991,07 Hz ile 143 frame yaklaşık 2,9797 ms eder. Zaman çözünürlüğü bir frame, yaklaşık 20,8 µs’dir. Fazlar aynı açılışta denendi. Sonuç bu kartın 64-frame Phase 1 konfigürasyonuna aittir.

İlk iki diagnostic açılışında TX DMA FIFO hatası görüldü. TX için BSP’deki FIFO/full-threshold ayarı uygulandı, RX direct mode’da kaldı. Tablodaki ölçümler bu ayarlarla alındı. Kablo çıkarılınca aynı ayarlarla güncellenen normal SRAM pass-through doğrulanarak tekrar başlatıldı. İki SWD okumada block sayacı 1044’ten 1697’ye yükseldi, fault sıfırdı. Güncel Flash ve SRAM BIN boyutları 37.724 byte. Aşağıdaki ilk bring-up kayıtları FIFO değişikliği öncesine aittir.

Ham capture SHA-256 `D97A9C5C7E326A06AC79CE1CC29B27F9DCE7CAED148AE8454AD9010AE150AC5B`. Sekiz ölçümü yeniden hesaplamak için proje kökünde aşağıdaki komutu çalıştırın.

```sh
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin
```

### Ses bağlıyken yapılan kontrol

19.10.34–19.10.38 arasında kart çalışırken SWD üzerinden altı giriş penceresi örneklendi. Pencere uzunlukları 64–1728 stereo frame arasındaydı. En yüksek peak solda −8,90 dBFS, sağda −7,99 dBFS oldu. Pencere RMS değerleri solda −28,67 ile −16,75 dBFS, sağda −29,97 ile −16,68 dBFS arasındaydı. Okumalarda iki kanalın CLIP zaman damgaları ve `stream_fault` sıfırdı. Bu değerler çalışan meter üzerinden alınan kısa örneklerdir. Ayrıca çıkışa giden TX DMA belleğinin 64 frame'lik bölümünde mutlak peak değerleri solda 6160, sağda 9366 PCM count olarak okundu.

### SWD örnekleri

Saatler İstanbul yerel saatidir. `max_block_cycles`, iki DMA callback’inin eşleşmesinden sonra `audio_process_block` ve çıkış memory barrier’ını kapsar. ISR giriş/çıkışı, ADC ve DAC gecikmeleri bu sayıya dahil değildir.

| Saat | processed_blocks | max_block_cycles | stream_fault |
|---|---:|---:|---:|
| 18.51.36,275 | 21061 | 2795 | 0 |
| 18.51.39,375 | 23378 | 2795 | 0 |
| 18.51.42,453 | 25687 | 2795 | 0 |

SRAM test build’i debug erişimi için foreground boşta iken çekirdeği uyanık tutar. Flash build’i `WFI` kullanır. İlk SRAM denemesinde LCD açıldı, iki HOTPLUG sorgusunda ROM table okunamadı. Tablodaki ölçümler uyanık çekirdekli build’den alınmıştır. Üretim flash build’i için derleme ve image testi tamamlandı. Fiziksel çalışma kanıtı SRAM build’ine aittir. Flash BIN SHA-256 `A091CFEA4C610A54B6AF8C95D3BDB49C0D96C0030C02DA73BC6C44D48F00DB69`, ölçülen SRAM BIN SHA-256 `BD386456D61D0CE1F7AE451255A5653A6463F5AEF2E0E891FEA32AFABB736DC8`.

### Önceki fiziksel referans

Aynı ST-LINK ve önceki fotoğraf kaydı kartı MB1191-C03 / STM32F746NGH6 ile eşleştiriyor. Programmer probe etiketi STM32F7508-DK, ortak MCU family ID’si 0x449. 9 Aralık kayıtlarında 200 MHz ve D-Cache kapalıyken iki beş-hedefli touch testi, 424 saniyelik gözlem ve `sdramErrors=0` var. Bu projede aynı 256 giriş (`0xA55A0000 ^ i`) yeni SDRAM section’ında 216 MHz core ve açık D-Cache ile tekrar geçti. Önceki testin touch ve uzun süre kapsamı o firmware’e aittir. Önceki proje içinde Xone:96 analog gain veya latency kalibrasyonu bulunmadı. [Önceki kaynak](<../../drc mp can/firmware/discovery-test/main.c>) · [Önceki fiziksel kabul](<../../drc mp can/hardware/discovery-2026-12-09/FINAL-TEST-RESULT.json>)

## Analog kabul prosedürü

1. Mavi CN11 ve yeşil CN10 için stereo 3,5 mm TRS breakout kullanın (tip L, ring R, sleeve common). Xone üzerinde L ve R ayrı jack’lardır. İlk denemede SND seviyesini düşürün ve RTN CUE üzerinden dinleyin. **Phase 1 dry pass-through** çalıştırır.
2. Önce sola, sonra sağa 1 kHz sinüs uygulayın. İlgili meter ve aynı CN10 kanalındaki sinyali doğrulayın. Seviye sabitken sinüsün RMS göstergesi peak göstergesinden yaklaşık 3 dB aşağıda görünmelidir.
3. Sinyali kontrollü olarak artırın. Girişte peak yaklaşık −0,21 dBFS’ye ulaştığında ilgili CLIP göstergesinin yanmasını, seviye düşünce yaklaşık 750 ms sonra sönmesini gözleyin. Normal send seviyesini CLIP altında bırakın. CN11 gerilimini ve kullandığınız Xone gain/send ayarlarını kaydedin. Düşük dijital seviyede analog distorsiyon varsa analog send’i azaltarak tekrar ölçün.
4. Kısa ve düşük seviyeli bir pulse’u hem CN11’e hem ölçüm arayüzünün bir kanalına dağıtın. CN10’u aynı arayüzün ikinci kanalında eşzamanlı kaydedin. İki kanala aynı pulse’u doğrudan vererek referans kanal farkını ölçüp çıkarın. Her iki stereo kanal için örnek farkını örnekleme hızına bölün. 48 kHz ölçümde hedef **240 sample’dan az**, yani **5 ms altında**. Birkaç farklı DMA fazında tekrarlayın ve en büyük gecikmeyi kaydedin.
5. Silence, tek kanal sinüs ve stereo müzik ile ekran güncellenirken en az 10 dakika çalıştırın. Dropout, donmuş peak veya fault ekranı olup olmadığını gözleyin. Sayaçlar için debugger’dan `processed_blocks`, `stream_fault` ve `max_block_cycles` okuyun. Bu uzun süre testi henüz yapılmadı.

LCD açılmadan LED sabit yanarsa `board_stage` değerleri 1 clock, 2 FMC init, 3 SDRAM deseni, 4 LTDC init aşamasını gösterir. LCD’de `AUDIO STOPPED` ile çıkan numaralar sırasıyla 1 SAI clock, 2 SAI init, 3 DMA init/start, 4 codec, 5 callback sırası, 6 block deadline, 7 SAI/DMA transfer hatası, 8 foreground penceresinde block alınamaması anlamına gelir.
