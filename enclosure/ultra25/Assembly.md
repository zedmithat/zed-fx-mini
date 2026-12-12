# ZED FX MINI Ultra 25

## Referans ölçüleri

Kaynak dosya `MB1191B-V14 v3.step`. Aşağıdaki değerler kart dosyasının kendi koordinatlarında mm cinsindendir. Z = 0, PCB’nin komponent tarafındaki yüzüdür. Ekran negatif Z tarafındadır. Arka soketlere dışarıdan giren fişler kart koordinatlarında +Y yönünde ilerler.

| Bileşen | X min … max | Y min … max | Z min … max |
|---|---:|---:|---:|
| PCB | 190,059 … 320,059 | 226,238 … 306,238 | −2,2606 … 0 |
| LCD dış bloğu | 202,059 … 308,059 | 232,238 … 300,238 | −8,3114 … −2,3114 |
| CN10 Line-Out | 199,355 … 208,355 | 225,273 … 242,273 | −0,800 … 5,000 |
| CN11 Line-In | 210,555 … 219,555 | 225,273 … 242,273 | −0,800 … 5,000 |
| CN14 ST-LINK Mini-B | 294,482 … 304,382 | 224,565 … 233,775 | −1,000 … 3,930 |
| Micro-USB | 256,470 … 265,120 | 225,275 … 231,175 | −0,446 … 2,910 |
| Micro-USB | 273,963 … 282,613 | 225,343 … 231,243 | −0,446 … 2,910 |
| Ethernet | 229,719 … 248,719 | 224,586 … 251,586 | −0,619 … 14,581 |
| Arduino header grubunun zarfı | 252,487 … 305,370 | 247,614 … 294,858 | −0,0125 … 8,9875 |

PCB ölçüsü 130,000 × 80,000 × 2,2606 mm. Dört delik Ø3,250 mm. Merkezler (194,059; 230,238), (316,059; 230,238), (194,059; 302,238) ve (316,059; 302,238) mm. LCD dış yüzü ekrana bakan PCB yüzünden 6,0508 mm yukarıdadır. Kaynak model LCD’yi 106 × 68 × 6 mm boyutlu altı düz yüzlü bir blokla temsil eder.

Aktif piksel sınırının kaynağı fiziksel olarak onaylanmış önceki maskedir. En dar açıklık 95,04 × 53,86 mm. Bu açıklığın kaynak STEP koordinatlarına taşınmış tasarım sınırları X 207,289 … 302,329 ve Y 241,958 … 295,818 mm’dir. Açıklığın cama uzaklığı nominal 0,50 mm, dışa açılan pah 45°’dir.

## Soket kesitleri

CN10 ve CN11 ağız merkezleri sırasıyla (203,855; 225,273; 2,500) ve (215,055; 225,273; 2,500) mm’dir. Ø5,00 mm dış bilezik için iki ayrı Ø5,40 mm delik vardır. Ortak dış cep 22,85 × 11,65 mm’dir. Gövde ince geçiş kesitinde 1,20 mm kalınlığındadır. PCB kenarının geçtiği yerde içten ayrıca boşaltılmıştır.

CN14 için STEP’teki iki derinlikteki soket gövde profili kullanıldı. Her USB soketinin fiş cebi 14 × 9 mm, cep köşe yarıçapı 0,85 mm’dir. Ethernet gövde geçişi 17,90 × 14,50 mm, dış cep 19 × 16 mm’dir. C03 şemasında CN14, USB Mini-B olarak tanımlanır. [ST C03 şeması, sayfa 4](https://www.st.com/resource/en/schematic_pack/mb1191-f746ngh6-c03-schematic.pdf#page=4)

`PortProfiles.json` içindeki gövde zarfları kaynak STEP’ten üçgenleştirilmiş dış konturlardır. Dairesel ses geçişleri analitik silindirdir. Diğer açıklıklar çokgen profillidir. Kesit koordinatlarında x = STEP X − 255,05892 ve z = −8,3114 − STEP Z. Derinlik ekseni y = 266,23804 − STEP Y. Ses ve USB ceplerinin tabanı y = 41,70 mm, Ethernet cebinin tabanı y = 40,85 mm’dir. Dış yüz y = 42,55 mm, kart kenarı için açılan iç kanalın sonu y = 40,50 mm’dir. Ses ve USB ceplerinde kanalın üzerinde 1,20 mm duvar kalır.

## Baskı ve prova

1. Ekran ve soketleri birlikte denemek için `fit_test_jig.stl` kullanın. Yalnızca soketleri denemek için `rear_port_trial_1p2.stl` aynı kesiti taşır. Şablon dört kart deliğini, 2 mm ön maskeyi ve entegre arka şeridi aynı parçada taşır. Kartı ekran tarafı şablona bakacak şekilde soket yönünde kaydırın. Dört ayakta oturmaya, ekran köşelerinde piksel kaybına ve kabloların tam oturmasına bakın. Baskı süresi yazıcı ve dilimleme profiline bağlıdır.
2. Ana gövde ekran yüzü tablaya gelecek şekilde, yan parçalar düz dış yüzlerinden, taban düz olarak basılacak yönde dışa aktarıldı. Şablonun düz ön yüzü tablaya gelir. Dilimleyicide geçiş deliklerinin tavanlarını kontrol edin; en geniş köprü Ethernet açıklığındadır.
3. Kasa ölçüsü yan paneller dahil 146 × 105,6 × 61,17 mm. Yanlar 3,5 mm, duvarlar 2,9 mm, tavan 3 mm. Gövde ve yan panellerin ön üst, arka üst ve arka duvar geçişlerinde aynı R3 yayları kullanılır. Kart yan kılavuzları nominal 0,5 mm paylıdır. B2’ye alt kapak sökülerek erişilir.
4. Ana gövdedeki dört PCB ayağına ve ön/arka duvarlarda bulunan dört sabit kapak yuvasına Ø4,6 mm deliğe uygun M3 ısı gömme insert takın. Kör delik derinliği PCB ayaklarında 5,2 mm, kapak yuvalarında 6,5 mm’dir.
5. Gövdeyi ekran yüzü aşağı bakacak şekilde yerleştirin. Kartı ekrana paralel tutun, soketleri arka geçişlerin yaklaşık 3,5 mm önünde hizalayın ve kartı açık tabandan içeri alın. Kartı arkaya kaydırıp delikleri ayaklara oturtun. Dört M3 × 6 mm vidayla sabitleyin. Arka iki vidaya içeriden kısa kollu alyanla ulaşabilirsiniz.
6. Düz alt kapağı doğrudan gövdeye dört M3 × 8 mm havşa başlı vidayla bağlayın. Her yan paneli üç M3 × 8 mm havşa başlı plastik vidasıyla sabitleyin. Dar ön uçta tek vida, yüksek arka uçta ise biri üstte ve biri altta iki vida bulunur. Ön vida merkezi ön kenardan 7,5 mm içeridedir. Yan paneller takılıyken alt kapak sökülebilir. Bakım için önce alt kapağı açın.
7. Altta dört adet Ø10,5 × 1,5 mm lastik ayak cebi vardır. Alt vida havşasının kenarı ile kapak kenarı arasında en az 8,1 mm malzeme bulunur. Bu sürümün gövde, taban ve yan parçalarını aynı paketten basın.

## Doğrulama kapsamı

ScanRuler montaj STEP’inde dört ayrı katı bulunur. Prova şablonu bağımsız beşinci parçadır. Kontroller kart ve kasa çakışmasını, kartın alttan takılıp arkaya kayma hareketini ve fiş başlıklarının cep tabanına kadar girişini kapsar. İki Ø11 mm ses kablosu başlığı, üç adet 13 × 8 mm USB kablo başlığı ve 17 × 14 mm Ethernet fiş başlığı birlikte, 36 mm boyunca modellendi. Geniş başlığı soket ağzına dayanan fiş modelinde tam oturma için ses jaklarında yaklaşık 0,73 mm, iki Micro-USB sokette sırasıyla 0,73 ve 0,79 mm, ST-LINK Mini-B sokette 0,03 mm ek dar boyun uzunluğu gerekir. Raporlama eşiği 0,001 mm³’tür. STEP kaynak revizyonu B-V14, fiziksel kart üzerindeki işaret MB1191C’dir. Ön maskenin örtme miktarı fiziksel olarak onaylanmıştır. Yeni entegre arka şeridin baskı toleransı, fişin kontak kavraması ve Ethernet mandalına erişim fiziksel prova gerektirir. Önizlemede ekran önceki firmware yönünde gösterilir.

## CAD dosyalarını doğrulama

Python ortamına build123d 0.14.0, NumPy ve SciPy kur. Kartın referans STEP dosyasını komut satırında belirt. Kontrol, orijinal montajdaki bileşen yerleşimlerini kullanır. Proje kökünden çalıştır.

~~~powershell
python -m pip install build123d==0.14.0 numpy scipy
python enclosure/ultra25/verify_ultra.py "$env:USERPROFILE/Downloads/MB1191B-V14 v3.step"
~~~

Kontrol çıktısındaki **Flush boot overlap** satırları gövdesi sokete kadar uzanan geniş fişler içindir. Dar boyun gereksinimleri yukarıda verilmiştir. Standart kontrolün sonuç satırı **Intersections over 0.001 mm3** ile başlar. Referans modelin 800 yerleşimi üzerinde bu liste boş çıktı.

Üretim betiği build_ultra.py parça STEP ve STL dosyalarını yeniden yazar. build_rear_trial.py arka soket provasını üretir. Kasa geometrisi için ortak yardımcılar wedge150 klasöründen, konturlar c03 klasöründen okunur. Baskı için doğrudan ultra25 içindeki STL dosyalarını kullanabilirsin.
