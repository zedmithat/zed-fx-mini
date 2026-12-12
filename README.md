# ZED FX MINI

**STM32F746G-DISCO üzerinde çalışan, Xone:96 için dokunmatik stereo efekt ünitesi.** Bir parmakla X-Y pad üzerinde sesi şekillendirirken diğer parmakla HOLD, TAP ve efekt seçimini kontrol edebilirsin. Club sürümü paralel Send/Return hattına yalnızca efekt sinyali gönderir.

[İlk sürüm adayı](https://github.com/zedmithat/zed-fx-mini/releases/tag/v1.0.0-rc.1) · [Montaj](enclosure/ultra25/Assembly.md) · [Kontroller ve DSP](docs/club-ui.md) · [Otomatik tempo](docs/auto-tempo.md)

<p align="center">
  <img src="docs/boot.png" width="48%" alt="ZED FX MINI açılış ekranı">
  <img src="docs/club.png" width="48%" alt="DD-7 pad, Bank B, stereo seviye ve tempo kontrolleri">
</p>

*Görüntüler firmware’in ekran testinden alındı. Sağdaki EXT göstergesi testin ürettiği MIDI Clock verisini kullanıyor.*

## İlk kurulum

- **Kart** · STM32F746G-DISCO, 480 × 272 kapasitif ekran, WM8994 ve 8 MiB SDRAM. Kasa soketleri arkaya bakar. Ekran ve dokunma koordinatları bu yönde çalışır.
- **Firmware** · [Flash dosyasını indir](https://github.com/zedmithat/zed-fx-mini/releases/download/v1.0.0-rc.1/zed-fx-mini-1.0.0-rc.1.bin). CN14 üzerinden ST-LINK’e bağlan. STM32CubeProgrammer’da SWD seç, BIN için başlangıç adresini `0x08000000` yap, programla ve doğrula. Reset sonrası DD-7 ve otomatik tempo açılır. Programlama karttaki uygulamayı değiştirir.
- **Besleme** · Testlerde bilgisayara bağlı CN14 Mini-B ve JP1 üzerindeki 5V-link kullanıldı. Bağımsız kullanım için [besleme seçeneklerini](docs/c03-hardware.md) incele.

## Xone:96 bağlantısı

İki adet stereo Y kablo gerekir. Her kablonun mikser ucunda iki adet 6,35 mm mono TS, cihaz ucunda bir adet 3,5 mm stereo TRS fiş bulunur.

| Sinyal | Çıkış | Giriş |
|---|---|---|
| Gönderme | Xone:96 **SND 1** · üst L, alt R | ZED **CN11** · mavi |
| Efekt dönüşü | ZED **CN10** · yeşil | Xone:96 **RTN A** · üst L/M, alt R |

~~~mermaid
flowchart LR
  source["Müzik kanalı"] --> mix["Ana miks"]
  source --> send["SND 1 · L/R"]
  send --> input["CN11 · IN"]
  input --> fx["ZED FX MINI · %100 wet"]
  fx --> output["CN10 · OUT"]
  output --> rtn["RTN A · L/R"]
  rtn --> mix
  style input fill:#0758a3,color:#fff
  style output fill:#00684a,color:#fff
~~~

1. Return fader’ını indir. Arka panelde **Line** seç. A kanalının kaynağını **RTN** yap. A kanalındaki **SEND 1** kontrolünü kapalı tut.
2. Müziğin çaldığı kanalda SEND 1’i yavaşça artır. L/R göstergelerinde son kırmızı LED yanarsa gönderme seviyesini düşür.
3. A kanalını CUE ile dinle. DD-7 seçiliyken kısa bir vuruş boyunca pad’e dokun. Gecikmeli tekrarı duyduğunda A fader’ı ile dönüş miktarını ayarla.

[Allen & Heath Xone:96 kılavuzu](https://support.allen-heath.com/hc/en-gb/articles/43053562464017-Xone-96-User-Guide) · [Kart şeması, C03](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf)

## Sekiz efekt

| Bank A | İşlev | Bank B | İşlev |
|---|---|---|---|
| TAPE | Tempo senkronlu dub delay | DD-7 | Ping-pong delay, SYNC / FREE ve Freeze |
| FILT | Rezonanslı filtre | BLKH | Modülasyonlu koyu stereo reverb |
| ROLL | 1/4 ile 1/64 arasında ritmik tekrar | GATE | Beş ritmik bölüm ve ayarlanabilir gate genişliği |
| VERB | Stereo plate reverb | DRIV | LPF / OPEN / HPF ve asimetrik drive |

- **BANK A/B** karşı bankadaki aynı sıraya geçer. Efekt değişiminde HOLD çözülür. Ses 256 frame boyunca kısılır ve yeni efekt 256 frame boyunca açılır.
- **HOLD** delay ve reverb kuyruklarını dondurur. ROLL döngüsünü sürdürür. FILT, GATE ve DRIV için son pad konumunu tutar.
- **TAP** ile elle 60–180 BPM girilir. **700 ms basılı tutmak** otomatik takibi açar. SEEK sırasında son tempo korunur. AUTO, girişteki ritme kilitlendiğini gösterir. Otomatik aralık 95–155 BPM’dir.

## 25° masaüstü kasa

[STL baskı paketini indir](https://github.com/zedmithat/zed-fx-mini/releases/download/v1.0.0-rc.1/zed-fx-mini-ultra25-print.zip) · [Montaj STEP](enclosure/ultra25/Ultra25.step) · [Ahşap paneller](enclosure/ultra25/WoodPanels.md)

![Ultra 25 kasa, arka panel ve prova şablonu](enclosure/ultra25/overview.png)

*CAD önizlemesindeki ekran eski prototipi gösterir. Güncel ekran yönü ve düğmeler sayfanın üstündeki görüntülerdedir.*

146 × 105,6 × 61,17 mm kasa dört baskıdan oluşur. Üst gövde, alt kapak ve bir çift yan panel bas. Düz veya ahşap dokulu yan panellerden bir çift seç. İsteğe bağlı `fit_test_jig.stl` ile önce ekranı ve fişlerini dene. Ses fişinin geniş gövdesi soket ağzına kadar geliyorsa yaklaşık 0,73 mm ek dar boyun payı gerekir.

## Kaynaktan derleme

Tam [STM32CubeF7 1.17.4](https://www.st.com/en/embedded-software/stm32cubef7.html) paketi, GNU Arm Embedded 13.3.1, CMake 3.20+, Ninja ve Python 3 kullanıldı. CMake, Ninja ve Arm araçlarının dizinlerini PATH’e ekle. Aşağıdaki PowerShell komutlarını depo kökünde çalıştır.

~~~powershell
$env:CUBE_F7_ROOT = "$env:USERPROFILE/STM32Cube/Repository/STM32Cube_FW_F7_V1.17.4"
cmake -S . -B build-club-flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" -DXONE_CLUB_UI=ON -DPHASE1_SRAM=OFF
cmake --build build-club-flash
python tests/verify_image.py build-club-flash/xone_club.elf
~~~

Çıktılar `xone_club.elf`, `xone_club.bin` ve `xone_club.map` dosyalarıdır. **XONE_CLUB_UI=ON** sekiz efektli sürümü seçer. Seçenekler kapalıyken CMake ilk donanım testi olan pass-through hedefini derler. [Geçici SRAM çalıştırma ve bellek yerleşimi](docs/club-ui.md)

## Testler ve ölçüm kapsamı

| Kontrol | Sonuç |
|---|---|
| Host | 10 C test programı. PCM, efektler, anahtarlama, tempo, dokunma ve LCD |
| Analog loopback | Önceki üç kart kaydında 24 ölçüm, 143–144 frame, 2,9797–3,0006 ms. Efektin müzikal gecikmesi hariç |
| Kalıcı sürüm | ST-LINK ile yazma ve doğrulama, reset sonrası Flash açılışı, 14.873 blokta 0 stream hatası |
| Kasa | Baskı ve montaj tamamlandı. STEP kontrolünde 800 yerleşim incelendi |
| Xone:96 | Gerçek mikser ile stereo Send/Return seviyesi, gürültü ve kanal izolasyonu kabul testi bekliyor |

Visual Studio 2022 x64 Native Tools terminalinde `tests\run-host.cmd` çalıştır. C testleri STM32CubeF7 kurulumu gerektirmez. Fiziksel test kayıtlarını tekrar değerlendirmek için aşağıdaki komutu kullan.

~~~powershell
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin tests/evidence/loopback-unified-2026-12-12.bin tests/evidence/loopback-round-led-2026-12-12.bin
~~~

## Proje dizinleri

| Dizin | İçerik |
|---|---|
| [audio](audio/) | DSP modülleri, kontrol veri yolu, ortak SDRAM havuzu ve tempo |
| [board](board/) · [src](src/) | WM8994, SAI2 + DMA, MPU, girişler ve ana döngü |
| [ui](ui/) | Club paneli, bitmap fontu ve açılış grafikleri |
| [cmake](cmake/) · [linker](linker/) | ARM araç zinciri ve bellek haritası |
| [tests](tests/) · [tools](tools/) | Host testleri, kart profili, SRAM yükleyici ve ölçüm kayıtları |
| [enclosure/ultra25](enclosure/ultra25/) | STEP, STL, profil verileri, Python üretim ve doğrulama araçları |
| [docs](docs/) | Club UI, Auto Tempo ve önceki prototiplerin test günlükleri |

[Harici bileşenler ve lisans bildirimleri](NOTICE.md)
