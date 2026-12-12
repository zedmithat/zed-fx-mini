# ZED FX MINI otomatik tempo

Club UI otomatik aramayla açılır. Sağ alttaki büyük **TAP** düğmesine kısa dokunuş manuel tempoya geçer. Aynı düğmeyi **700 ms** basılı tutmak otomatik takibi açar. Üstteki BPM alanı da tempo kaynağını değiştirir. **SEEK** güvenilir ritim aranırken, **AUTO** ritim bulunduğunda, **TAP** manuel tempoda ve **EXT** etkin MIDI Clock sırasında görünür. SEEK sırasında efektler son geçerli BPM ile çalışır.

## Algılama ve bellek

IRQ, stereo ortalamayı 48 kHz’de 150 Hz ikinci dereceden Butterworth LPF ile süzer. Eski dedektörün ters polarite desteğini korumak için orta kanal yan kanala göre 32 kat bastırıldığında yalnızca analizde sol kanala geçer. Her 480 frame’de bir kick gücü yayınlanır. Kick gücü geniş bant gücünün %0,3’ünden düşükse o dilim sessiz sayılır. Efektin giriş sesi değişmez.

Dört saniyelik atomik enerji halkası ve foreground analiz alanı 400’er float büyüklüğündedir. ARM derlemesinde modülün statik verisi toplam 3352 byte dahili RAM kullanır. Ana döngü yaklaşık 250 ms aralıklarla kronolojik kopya alır. IRQ kopya sırasında yeni değer yayınlarsa foreground sonraki turda yeniden dener. Pozitif enerji artışı, hareketli enerjiye oranlanır. 100 Hz örneklemede 39–63 örnek gecikmede normalize korelasyon, parabolik tepe ve eşleşen vuruşların ortalama aralığı kullanılır. AUTO aralığı 95–155 BPM, manuel TAP aralığı 60–180 BPM’dir.

Güven, (tepe − ortalama) / tepe olarak hesaplanır. Korelasyon en az 0,47 ve güven en az 0,38 olmalıdır. Daha zayıf ama belirgin bir ritimde korelasyon en az 0,33 ve güven en az 0,62 olmalıdır. Son 750 ms içinde enerji artışı gerekir. Üç uyumlu tahmin sonrasında BPM, 0,25 katsayılı IIR ile güncellenir. Geçerli TAP, takip geçmişini sıfırlar. Sessizlikte veya yetersiz güvende global BPM korunur.

## Karşılaştırma

Aynı 24 saniyelik PCM kesitlerinde yeni dedektör beşinci saniyede kilitlendi. French Kiss’te 123,3–123,4 BPM, How You Feel’de 127,9–128,1 BPM okundu. Önceki sürüm bu kesitlerde sırasıyla 123,5 ve 128,1 BPM verdi. Sentetik testler aralık uçlarını, düşük seviyeyi, ters polariteyi, ritim değişimini, geçmiş sıfırlamayı, hi-hat, sessizlik ve 60 Hz uğultuyu kapsar.

---

## Önceki prototipin ölçümleri ve kullanım kayıtları


Bu sürüm REVERB, KILL-DRY ve AUTO açık başlar. CN11’e düzenli vuruş içeren müziği verin. Xone:96 ile kullandığınızda send’den karta ulaşan bölüm tempo analizinin kaynağıdır. Pad’e basmanız gerekmez.

- **AUTO SEEK** ritim aranıyor demektir. Delay ve Roll son geçerli BPM ile devam eder. Açılış değeri 120 BPM’dir.
- **AUTO LOCK** iki ardışık tahminin uyumlu olduğunu gösterir. BPM ve nota süreleri birlikte güncellenir. Bu mod tempo hızını takip eder. Roll başlangıcını downbeat’e hizalamaz.
- **TAP** ilk dokunuşta MANUAL’a geçer. Sonraki dokunuşlarla tempo girilir. Yeniden otomatik takip için BPM göstergesine dokunun. HOLD dört efektte de önceki davranışını korur.

## Algılama

Önceki Mixxx/ZED test projesindeki `inspect-test-track-onsets.py` yönteminden 35–150 Hz bandındaki enerji artışları temel alındı. Stereo kanalların enerjileri ayrı hesaplanır ve toplanır. DMA interrupt’ı 256 frame’de bir bass ve geniş bant enerji çiftini sınırlı bir kuyruğa bırakır. Foreground, envelope artışlarını ve gecikmeli korelasyonu hesaplar. Kuyruk taşmasında tracker geçmişi sıfırlanır. Dinamik bellek kullanılmaz.

60–180 BPM aralığı taranır. İlk tahmin en az dört saniyelik gözlem ve iki uyumlu değerlendirme ister. Sessizlikte son BPM korunur. Senkoplu, yarım zamanlı veya kick içermeyen müzikte vuruş seçimi belirsiz olabilir. Xone send kapalıysa kart yeni müziği duyamaz.

## Doğrulama

Önceki tanılama betiği ve yeni firmware algoritması aynı parçaların 30–54 saniye bölümlerinde karşılaştırıldı. Eski betiğin ilk 6 saniyelik kick aralıkları kullanıldı.

| Girdi | Önceki onset aralıkları | Yeni host ölçümü |
|---|---|---|
| Lil Louis – French Kiss | Çoğunlukla 485–490 ms | 5. saniyede 123,5 BPM, 24. saniyeye kadar aynı |
| ANOTR, Leven Kali, Erik Bandt – How You Feel | Ardışık dört aralık ortalama yaklaşık 469 ms | 5. saniyede 128,1 BPM, 24. saniyeye kadar aynı |

Bunlar iki bölümün ölçümleridir. French Kiss’in ilerleyen tempo değişimleri bu testin dışındadır. Host’ta yedi düzenli sentetik ritimle 60–180 BPM aralığı, düşük seviyeye ve başka tempoya geçiş, ters fazlı stereo, sessizlik ve sürekli 60 Hz uğultu denendi. UI testinde MANUAL seçiliyken gelen müzik tempoyu değiştirmedi. Otomatiğe dönüşte 125 BPM algılandı ve sessizlikte korundu.

SRAM image kartta ST-LINK ile doğrulandı. 28.824 block sonundaki SWD okumasında `stream_fault=0`, `CFSR=HFSR=0`, en uzun DSP süresi 119.102 cycle (551 µs) ve son tempo 119,9 BPM’di. O okumada tracker SEEK durumundaydı. Kart girişindeki parçanın temposu bağımsız bir referansla ölçülmedi. Önceki 2,98 ms analog round-trip ölçümü Phase 1 pass-through’a aittir.

Sonraki SWD okumasında 83.080 block, AUTO açık, SEEK ve sıfır stream fault görüldü. O ana kadarki en yüksek DSP süresi 128.887 cycle (597 µs) oldu. Firmware'in geç kalma sınırı 144.000 cycle’dır.

Kullanıcı CN11’e bağlı kaynakla yaptığı denemede ekrandaki otomatik BPM değerinin doğru olduğunu onayladı. Bu dinleme için parça adı ve sayısal referans BPM bildirilmedi.

## Derleme

README’deki CubeF7 ve ARM toolchain ortamında çalıştırın.

```powershell
cmake -S . -B build-auto-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_AUTO_TEMPO=ON"
cmake --build build-auto-ram
python tests/verify_image.py build-auto-ram/xone_auto_tempo.elf
./tools/start-sram.ps1 -Serial $serial -Image build-auto-ram/xone_auto_tempo.bin
```

Kartta çalışan SRAM BIN SHA-256 değeri `EE948753CD52FB40E954F7C8159BE1333E2F834916AD4F09833A9E11894D3C06`. Kalıcı Flash için ayrı bir dizinde `PHASE1_SRAM=OFF` ile derlenen image da ELF denetimini geçti.

Visual Studio x64 Native Tools Command Prompt içinde host testlerini çalıştırın.

```bat
if not exist build-host mkdir build-host
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /Iaudio audio\auto_tempo.c tests\auto_tempo_test.c /Fobuild-host\ /Febuild-host\auto_tempo_test.exe
build-host\auto_tempo_test.exe
cl /nologo /std:c11 /experimental:c11atomics /O2 /W4 /WX /DXONE_AUTO_TEMPO /DXONE_PERFORMANCE /DXONE_STEREO_REVERB /DXONE_BEAT_ROLL /DXONE_DJ_FILTER /Iaudio /Iui /Itests\panel_bsp audio\audio_block.c audio\auto_tempo.c audio\tempo_sync.c audio\fx_engine.c audio\dj_filter.c audio\beat_roll.c audio\stereo_reverb.c ui\filter_panel.c tests\performance_test.c /Fobuild-host\ /Febuild-host\auto_panel_test.exe
build-host\auto_panel_test.exe
```

