# Dark Club · 480 × 272

Kart DD-7 ve otomatik BPM takibiyle açılır. CN11’e stereo line sinyali verip X-Y pad’e dokunduğunuzda CN10’dan %100 wet delay duyulur.

Açılışta 2,4 saniye boyunca önceki FX ONE cihazından alınan ZED amblemi gösterilir. Amblem 480 × 272 ekran için 264 × 110 piksele küçültüldü. Altında özgün Montserrat Medium 20 px bitmap karakterleri ve 4 px harf aralığıyla **ZED FX MINI** yazar. Animasyon foreground’da ilerlerken ses blokları işlenir.

## Donanım doğrulaması · yuvarlak LED sürümü

- İki sırada 12’şer LED var. Merkezler X=352+11i, Y=10 ve 24. 9×9 piksellik kutuların arasında 2 piksel bulunur. 81 baytlık maske ARGB8888 framebuffer’a tamsayıyla karıştırılır. Köşeler saydam, merkezler tam renktir. Renk durumu değişen LED’ler 40 ms aralıkla çizilir.
- Panel referansı −12 dBFS’dir. Eşikler −24, −20, −16, −12, −9, −6, −3, 0, +3, +6, +10 dB ve PK olarak dağıtılır. PK stereo PCM16 kanallarının her birinde 32000 genlikte yanar. RMS doğrudan yükselir, saniyede 18 dB düşer. Tek tepe LED’i 400 ms tutulur, sonra her 80 ms’de bir kademe iner.
- Her üst slotun dokunma alanı 58×36, görünen düğme genişliği 56 pikseldir. Sağdaki düğmeler X=362–477 arasında 116×76 pikseldir. HOLD, BANK A/B ve TAP sırasıyla Y=37, 116 ve 195 satırlarında başlar. Grup pad ile aynı Y=37–270 sınırlarını kullanır. BPM ve CPU metinleri X=288 ekseninde ortalanır. BPM metni Y=7–13, CPU metni Y=22–28 satırlarındadır. Grubun üstünde ve altında yedişer piksel bulunur. CPU çizim alanı (264,22) konumunda 48×7 pikseldir. Yazı tipi 95 karakterlik 5×7 bitmap tablosudur (475 bayt). Büyük düğme başlıklarında 2× ölçek kullanılır.
- WM8994 giriş PGA’sı 0 dB (0x18/0x1A kodu 0x0B), HPOUT1 −2 dB (0x1C/0x1D kodu 0x37). 0x2D ve 0x2E doğrudan DAC1’i seçer (0x0100), 0x440 DRC kapalıdır, 0x410=0x1800 stereo Hi-Fi HPF’yi açar. Analog bleed için fiziksel izolasyon ölçümü yapılmadı.
- DMA2 Stream4/Ch3 TX ve Stream7/Ch0 RX dairesel, FIFO full ve very high önceliklidir. İki akış aynı yarıyı bıraktığında RX invalidate, DSP ve TX clean çalışır. NVIC register okumalarında DMA ve SAI2 için 1, LTDC/LTDC_ER/DMA2D için 8, I2C3 ve SysTick için 15 görüldü. SPI/UART ses yolunda kullanılmıyor.
- MPU R0, 0xC0000000’dan başlayan 8 MiB SDRAM için TEX/C/B=1/1/1, XN, non-shareable. R2 ilk 2 MiB’ı TEX/C/B=1/0/0 olarak örter. LCD bölgesinde ES0290 write-through erratası nedeniyle normal non-cacheable bellek kullanıldı. R1, 0x20010000’da 1 KiB DMA alanını ve yalnızca profil hedefindeki R3, 0x20040000’da 64 KiB ölçüm alanını aynı non-cacheable niteliklerle tanımlar.
- Fiziksel loopback testinde iki kanal ve dört DMA fazındaki sekiz ölçüm 143 frame (2,9797 ms) verdi. Aynı ses sürücüsüyle, son LED maskesinden önceki SRAM stres imajında 195.539 blok sonunda hata kodu sıfır, maksimum 77.783 cycle (360,1 µs) görüldü. Son maskeli dinleme sürümünde LCD’den okunan 24×81 piksel bağımsız kapsama hesabıyla eşleşti.

| Son Flash hedefinde bellek denetimi | Sonuç |
|---|---|
| RX / TX | PASS · 0x20010000 / 0x20010200, her biri 512 bayt, 32 bayt hizalı |
| Framebuffer | PASS · 0xC0000000 ve 0xC0080000, her biri 522.240 bayt |
| FxSdramPool | PASS · 0xC0200000, 1.536.008 bayt. .sdram hizalama dahil 1.536.032 bayt, NOLOAD |
| Flash imajı | 86,28 KiB / 1.024 KiB (%8,43) |
| DTCM statik veri | 7,99 KiB / 64 KiB (%12,49), çalışma zamanı stack tüketimi hariç |
| SRAM1/2 statik veri | 1,00 KiB / 256 KiB (%0,39) |
| SDRAM bölümlerinin toplamı | 2.521,03 KiB / 8.192 KiB (%30,77), kullanılmayan rezerv alanlar hariç |

## Kontroller

Kasada kartın soketleri arkaya bakar. Menü ve açılış logosu bu yönde okunur. FT5336 temas paketi ana döngüde 5 ms hedef aralıkla tek I2C işleminde okunur. Panel çizimi ayrı bir 33 ms zamanlayıcıyla yürür. Aynı paketteki ilk pad teması X-Y kontrolüne gider. Üç düğme ve dört sekme, hangi parmağın dokunduğundan bağımsız olarak, basılma anında tetiklenir. Eşzamanlı banka ve sekme seçiminde yeni bankadaki slot kullanılır. Beş temaslı paket, parmak sırasının değişmesi ve tek parmağın kaldırılması host testinde sınandı. Kullanıcı gerçek kartta pad basılıyken BANK ve HOLD düğmelerinin kısa dokunuşla çalıştığını doğruladı.

| Alan | Kullanım |
|---|---|
| BANK A/B | Sağ ortadaki düğmeye ilk dokunuş diğer bankada aynı sıradaki efekti seçer ve HOLD kilidini çözer. İki bankada da çıkış %100 wet çalışır. |
| Üstteki dört sekme | A (Classic) sırasıyla TAPE, FILT, ROLL, VERB (FX_PLAT). B (Hawtin) DD-7, BLKH, GATE, DRIV içerir. Parmak sekmeye değdiğinde efekt seçilir. Pad’in sağ alt köşesinde çalan efektin adı görünür. |
| Sync ve BPM | Yeşil nokta GATE seçiliyken ses zarfını izler. Diğer efektlerde görüntülenen tempoda yanıp söner. TAP ile faz yeniden başlar. BPM alanına dokunarak AUTO takibini açıp kapatabilirsiniz. BPM’in altındaki CPU yüzdesi 250 ms arayla güncellenir. Ses analizi kaydın downbeat konumunu bildirmez. EXT, MIDI Clock giriş işlevine geçerli saat mesajları geldiğinde görünür. |
| L ve R | Her kanalda RMS dolu LED dizisiyle, peak en yüksek yanan segmentle gösterilir. Son kırmızı segment skalanın üst bölgesini gösterir ve giriş clip eşiğine ulaşıldığında yanar. |
| X-Y pad | Renkli halkalar etkin konumu gösterir. Dört köşede X, Y, filtre ve efekt bilgileri bulunur. Dalga izi CN11 girişini gösterir. |
| HOLD | TAPE, DD-7, PLAT ve BLKH kuyruklarını dondurur. ROLL yakaladığı döngüyü sürdürür. FILT, GATE ve DRIV son pad konumunda etkin kalır. |
| TAP | Her dokunuşta 100 ms yanar. Art arda dokunuşlarla 60–180 BPM aralığında manuel tempo girilir. 700 ms basılı tutunca 95–155 BPM otomatik takibi açılır. |

| Efekt | X | Y |
|---|---|---|
| DD-7 | SYNC modunda 1/32, 1/16, 1/8, 3/16D ve 1/4. Sol üstteki süreye dokunarak FREE modunda 20–800 ms seçilir | %10–95 feedback, 250–650 Hz feedback HPF |
| BLKH | %78–98,5 FDN feedback, 8–20 örnek modülasyon | 700 Hz–6,5 kHz feedback LPF |
| GATE | 1/4, 1/8, 1/8 triplet, 1/16, 1/32 | %15–85 duty, 1,5 ms attack ve 3,5 ms release zaman sabitleri |
| DRIV | LPF 180 Hz–16 kHz, ortada OPEN, sağda HPF 40 Hz–4,5 kHz | %0–100 drive, Q 1,4–2,2 |
| ROLL | 1/4, 1/8, 1/16, 1/32, 1/64 | Logaritmik 60 Hz–2,5 kHz HPF |

## Birleşik ses motoru

Sekme seçilince eski efektin kazancı 256 frame boyunca sıfıra iner. Yeni modül o noktada sadece küçük durum değişkenlerini başlatır. Geçmiş sayacı henüz yazılmamış örnekleri sessiz sayar. Sonraki 256 frame boyunca yeni efektin kazancı bire çıkar. 48 kHz’de her rampa 5,33 ms sürer. Kararlı durumda ses akışına ek tampon eklenmez. Efektler float olarak karışır. Son yumuşak limiter ±0,98 tam skalaya yaklaşır ve sonuç PCM16’ya çevrilir.

Foreground, `FxControlBus` kopyasına pad, HOLD, tempo, TAP ve routing bilgisini yazar ve tamamlanmış kopyanın indeksini atomik olarak yayımlar. DMA kesmesi her blokta tek bir kopya okur. `fx_table` her efekti başlatma, ses işleme ve ekrandaki parametreleri biçimlendirme işlevlerine bağlar. BANK A/B, hedef efekti ve kilidin çözülmesini tek kontrol güncellemesinde yayımlar.

| Paylaşılan SDRAM üyesi | Ayrı çalışırken kullandığı bayt |
|---|---:|
| TAPE | 1.536.008 |
| ROLL | 384.000 |
| PLAT (VERB) | 42.400 |
| DD-7 | 908.288 |
| BLKH | 204.800 |
| FILT, GATE, DRIV | 0 |

`FxSdramPool` toplam 1.536.008 bayt yer kaplar. Aktif framebuffer `0xC0000000`, ikinci framebuffer için ayrılan alan `0xC0080000`, ses havuzu `0xC0200000` adresindedir. Havuzun bitiş adresi hariç `0xC0377008` olur. LCD sürücüsü tek aktif framebuffer ve değişen alanları çizme yöntemini kullanır. Efekt havuzunu yalnızca CPU kullanır. FPU, ana kodda ve kesmelerde FZ ve DN açık çalışır.

**DD-7.** İlk tekrar 150 Hz giriş HPF’sinden geçer. Sonraki tekrarlar karşı kanala dönerken 12 dB/oktav HPF, 5,5 kHz LPF ve yumuşak saturation uygulanır. Kesirli okuma ve hızı sınırlanmış tek kutuplu süre geçişi ton kaydırır. HOLD giriş kazancını 3 ms’de kapatır. Sabitlenen çevrim, her turda filtreler atlanarak 0,998 geri beslenir. Eksik 0,002 aynı konumdaki kayıtla tamamlanır.

**BLKH.** 200 Hz stereo giriş HPF’sinden sonra kanal başına seri iki all-pass ve 1.973, 2.833, 3.793, 4.943 frame uzunluğunda dört FDN hattı gelir. Normalize Hadamard matrisi enerjiyi hatlara dağıtır. Fazları farklı dört yavaş sinüs gecikme okumalarını modüle eder. Hat içindeki 120 Hz HPF, ayarlanabilir LPF ve saturation her turda tonu şekillendirir. HOLD sırasında giriş 5 ms’de kapanır, geri besleme 0,999’a çıkar. Önceden yakalanan stereo sesin kısa bir bölümü tank kayıplarını besler.

**GATE.** Stereo kanallar ortak Q0.32 vuruş fazını izler. İlk dokunuş ve geçerli TAP kesmeyi açılış kenarından başlatır. MIDI Clock düzeltmeleri çeyrek nota başına 24 tick üzerinden uygulanır. 100 Hz HPF çıkışı, attack ve release için ayrı one-pole katsayılarıyla biçimlenen kazançla çarpılır.

**DRIV.** X’in ilk %45’i logaritmik LPF tarar, ortadaki %10 açık kalır, son %45 logaritmik HPF tarar. Seçilen bant 1–12× kazanç ve küçük pozitif bias ile Padé saturator’a girer. Ardından 20 Hz DC blocker, yaklaşık 11 kHz tone LPF ve `1 / (1 + 0.35 × (gain − 1))` telafisi gelir.

## Çizim ve ses süresi

Üst şerit 480 × 36, pad 360 × 236, sağ şerit 120 × 236 pikseldir. `ui/club_panel.c` mevcut framebuffer’a çizer. BSP üzerinden DMA2D dolguları kullanılır. Metin değişince kendi alanı, hedef hareket edince eski ve yeni konumu, dalga değişince etkilenen çizgi parçaları güncellenir. Meter ve scope için hedef 25 Hz, touch polling için 200 Hz’dir.

Scope, RX DMA’nın tamamladığı 64 stereo frame içinden 32 frame okur. İki kanaldan peak değeri daha yüksek olanı çizer. Kopyalama sırasında yarım tampon değişirse o gözlem atlanır. Çizim foreground’da yapılır.

RX ve TX için dairesel DMA tamponlarının her biri 512 bayttır. Bir yarı 256 bayt tutar. Linker iki tamponu SRAM1’deki `0x20010000–0x200103FF` aralığına koyar. MPU bu 1 KiB bölgeyi cache dışı yapar. Callback ayrıca RX okumasından önce invalidate ve TX yazımından sonra clean çağrılarını yapar. SAI2 ve ses DMA önceliği 1, LTDC ve DMA2D önceliği 8, BSP I²C önceliği 15’tir. Ses işlemcisi her iki DMA aynı yarıyı serbest bırakınca çalışır. Sıra kontrolü ve NDTR kontrolü tamponun DMA tarafından yeniden kullanılmasına kalan süreyi denetler. SDRAM veri yolu yükünün etkisi karttaki DWT sayacıyla ölçülür. [ST AN4839](https://www.st.com/resource/en/application_note/dm00272913-level-1-cache-on-stm32f7-series-and-stm32h7-series-stmicroelectronics.pdf)

## Derleme

README’deki CubeF7, GNU Arm, CMake ve Ninja ortamında normal dinleme sürümünü aşağıdaki komutlarla derleyin. SRAM yüklemesi için ST-LINK seri numarasını `$serial` değişkenine atayın.

```powershell
cmake -S . -B build-club-ram -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=ON" "-DXONE_CLUB_UI=ON"
cmake --build build-club-ram
python tests/verify_image.py build-club-ram/xone_club.elf
./tools/start-sram.ps1 -Serial $serial -Image build-club-ram/xone_club.bin
```

Kalıcı Flash için ayrı image derleyin.

```powershell
cmake -S . -B build-club-flash -G Ninja "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake" "-DPHASE1_SRAM=OFF" "-DXONE_CLUB_UI=ON"
cmake --build build-club-flash
python tests/verify_image.py build-club-flash/xone_club.elf
```

## Önceki prototiplerin doğrulama kayıtları · 11 Aralık 2026

- **Kartta dinleme.** Kullanıcı, DD-7 Freeze döngüsünün A/B ile Classic sekmeleri açıldığında çalmaya devam ettiğini doğruladı.

- **A/B sürümü.** Host testinde sekiz efekt sekmesi, dondurulmuş DD-7 çalarken üç banka geçişi ve pad basılıyken ikinci parmakla banka seçimi doğrulandı. Geçişler sırasındaki stereo çıkış, aynı döngünün geçiş öncesi PCM kaydıyla örnek örnek eşleşti. Aşağıdaki uzun DMA ölçümleri önceki Dark Club sürümüne aittir.

- **Kartta DMA.** Önceki Blackhole sürümünde AUDIO STOPPED 6 görülürken en uzun işlem 149.202 cycle idi. Blackhole zamanlama düzeltmesinden sonra yeni ekran açıkken sessiz SRAM profilinde sekiz efekt tarandı. Ardından 160.000 blok boyunca Blackhole pad konumu ve giriş seviyesi değiştirildi. Toplam 166.144 blokluk senaryo yaklaşık 222 saniye sürdü. 169.164 bloktaki SWD okumasında test tamamlanmıştı. Stream fault, CFSR, HFSR ve okuma anındaki LTDC hata bayrakları sıfırdı.
- **Kartta en uzun ölçülen blok.** DD-7 216 µs, BLKH 271 µs, GATE 103 µs ve DRIV 189 µs. Sekiz efektin tümünde en yüksek ölçüm önceki stereo reverb’de 96.573 cycle (447 µs) oldu. Yazılımın geç kalma sınırı 144.000 cycle (667 µs), 64 frame’lik blok periyodu 1.333 µs. Bunlar bu koşudaki DWT ölçümleridir. LCD karelerinin sunum süreleri ve analog round-trip bu koşuda ölçülmedi.
- **Host testleri.** DD-7 Freeze için 15 ms ve 1 s döngüler ayrı ayrı 600 s boyunca referans PCM ile karşılaştırıldı. Her iki stereo karşılaştırmada en büyük fark sıfırdı. Gater’ın beş bölümü, sentetik MIDI Clock fazı, %10 ve %90 duty için 3 ms kenarlar doğrulandı. Fiziksel DIN MIDI kaynağıyla faz ölçümü yapılmadı.
- **Ekran.** Host testinde aynı ST bitmap fontlarıyla sekmeler, sayfa geçişi, pad sınırları, HOLD, routing, TAP, MIDI ve değişmeyen LED’lerin yeniden çizilmemesi kontrol edildi. Kartta LTDC framebuffer görüntüsü SWD ile okundu. Test bitince ST-LINK ile normal dinleme sürümü SRAM’e yüklendi ve DMA akışı doğrulandı.

Kart stres testini tekrarlamak için ayrı bir SRAM build dizininde ek olarak `-DSIGNATURE_BOARD_PROFILE=ON` kullanın. Bu profil otomatik hareketler uygular ve çıkışı sessize alır. Testten sonra dinlemeye dönmek için normal SRAM image’ını tekrar yükleyin.

## Kasa montajı · 12 Aralık 2026

Host testinde kasa yönünden alınan menü ve açılış görüntüleri önceki doğrulanmış sürümle piksel piksel eşleşti. Pad’in dört köşesi ve iki parmakla banka geçişi sınandı. Kullanıcı SRAM sürümünde soketler arkadayken yazı yönünü, A/B seçimini ve sağ üstte hedefin parmağı izlemesini doğruladı. Bir SWD okumasında 14.571 blokta ses hata kodu sıfırdı. Kasa sürümü Flash’a yazıldı, 88.164 bayt geri okumayla doğrulandı ve karta donanım reseti uygulandı.

Kullanıcı reset sonrasında Flash sürümünde menünün düz açıldığını doğruladı. Xone:96 bağlı olmadığı için montaj sonrası stereo send/return dinlemesi ve iki ses fişinin tam oturması bekliyor.

## Birleşik motor doğrulaması · 12 Aralık 2026

CN10 ile CN11 fiziksel stereo kabloyla birleştirildi. Birleşik motorun SRAM ölçüm sürümünde DSP sentetik ses işlerken test kodu TX’e bilinen işareti verdi ve gerçek RX’i kaydetti. Sol ve sağ kanalların her birinde 0, 17, 37 ve 63 frame DMA fazlarında dönüş 144 frame, yani 3,0006 ms çıktı. Sekiz ölçümün korelasyonu 0,861 oldu. Önceki Phase 1 kaydında aynı analiz 143 frame ve 2,9797 ms veriyor. Bu ölçüm dönüştürücülerin ve DMA yolunun gecikmesini kapsar. DD-7 nota süresi ve BLKH tank gecikmesi wet çıkışta ayrıca duyulur. Analog kayıt, son limiter ve framebuffer rezervasyonu düzenlenmeden önce alındı. Ses DMA geometrisi iki derlemede de aynıdır.

```powershell
python tests/analyze_latency.py tests/evidence/loopback-2026-12-11.bin tests/evidence/loopback-unified-2026-12-12.bin
```

Host üzerinde DD-7 için 24 zaman ayarı, süre taramasındaki pitch hareketi ve geri besleme zincirinin frekans cevabı kontrol edildi. Y en üstteyken ikinci tekrarın birinciye RMS oranı 100 Hz’de 0,022, 1,2 kHz’de 0,890 ve 12 kHz’de 0,423 oldu. İki ayrı 600 saniyelik Freeze testinde 2.000 ve 48.000 frame çevrimler başlangıçtaki stereo kayıtla örnek örnek eşleşti. BLKH HOLD testinde giriş kapatıldıktan 30 saniye sonra stereo RMS 289,5 PCM birimi ölçüldü.

Nihai SRAM stres profilinde sekiz efekt tarandı, sonra DD-7 için 24.000 ve BLKH için 160.000 blok boyunca giriş ve kontroller değiştirildi. Son SWD okumasında `signature_profile_done=1`, `processed_blocks=192097`, `stream_fault=0`, `CFSR=HFSR=0` görüldü. Bu koşuda 216 MHz DWT sayacıyla gözlenen blok maksimumları aşağıdadır. DMA blok periyodu 1.333 µs, yazılımın geç kalma sınırı 667 µs’dir.

| Efekt | Cycle | Süre (µs) |
|---|---:|---:|
| TAPE | 27.765 | 128,54 |
| FILT | 36.269 | 167,91 |
| ROLL | 31.646 | 146,51 |
| PLAT | 47.408 | 219,48 |
| DD-7 | 43.118 | 199,62 |
| BLKH | 79.956 | 370,17 |
| GATE | 21.750 | 100,69 |
| DRIV | 37.263 | 172,51 |

Normal dinleme sürümünün 93.692 baytı Flash’a yazıldı, geri okuma doğrulandı ve donanım reseti uygulandı. Flash BIN SHA-256 değeri `2A11C8DBFF4216437BA473FE19F8606377FCEE2CFE1ECA4EECA3C6E4EB5F30C2`.

Kullanıcı reset sonrasında kartın DD-7 ekranında FREE ve SYNC arasında dokunarak geçişi doğruladı. Normal Flash sürümü çalışırken yapılan son SWD hot-plug denemesinde cihaz kimliği okunamadı. Yukarıdaki çevrim sayaçları SRAM stres profiline aittir.

ROLL için 60, 120 ve 180 BPM’de beş bölüm, sabit başlangıç, uzatma, kısaltma, sarma crossfade’i ve stereo HPF bağımsız bir filtre hesabıyla karşılaştırıldı. GATE’in beş hızı, TAP, MIDI fazı ve %15/%85 duty’de asimetrik zarfı sınandı. DRIV testinde OPEN konumunda DC ortalaması, harmonikler ve maksimum drive’da tepe çıkış seviyesi ölçüldü. Sekiz modülde önceden farklı veri yazılmış SDRAM ile sessiz giriş, 256 frame’lik geçişler, geçiş sırasında seçimden vazgeçme, değişken blok uzunluğu ve yerinde stereo işleme de test edildi.
