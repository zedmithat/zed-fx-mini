# Ahşap yan paneller

## Meşe çiziminden üretilen sürüm

`oak_panels` klasöründeki iki STL, düz iç montaj yüzü tablaya gelecek yöndedir. Aynı klasördeki STEP dosyalarında parçalar kasa montaj koordinatlarındadır. Fusion'a STEP dosyasını aktarınca damarlar katının dış yüzündeki kırpılmış B-spline yüzey olarak açılır.

Hazır parametrik STL dosyaları ultra25 dizinindedir. İsteğe bağlı meşe modeli için kendi vektör arşivini kullan. Python 3.11+ ortamında proje kökünden çalıştır.

```powershell
python -m pip install build123d==0.14.0 numpy scipy trimesh vtk pillow fonttools matplotlib
python enclosure/ultra25/make_oak_panels.py "$env:USERPROFILE/Downloads/oak-wood-vector-texture.zip"
```

`make_oak_panels.py` ZIP içindeki SVG'nin sekiz renk alanını işler. İnce noktaları süzer, iki panel için farklı bölgeler seçer ve koyu damarları içeri oyar. STL ve STEP arasındaki yükseklik farkını üçgen köşelerinde ve ağırlık merkezlerinde ölçer. Sonuçlar `oak_panels/verification.json` dosyasına yazılır. Fiziksel baskıda renk ve gölge kullanılan filamente, ışığa ve katmanlara bağlıdır.

## Parametrik damar sürümü

Kaynak çizim kullanmadan damar sıklığını ve derinliğini değiştirmek için aynı PowerShell oturumunda aşağıdaki komutu çalıştır.

```powershell
python enclosure/ultra25/displace_wood.py --grain-depth 0.43 --ring-scale 3.2 --fiber-freq 0.84
```

| Parametre | Etkisi |
|---|---|
| `--grain-depth` | En yüksek yüzey ile en derin oyuk arasındaki fark, mm. 0,35 ile 0,50 arasında bir değer seç. |
| `--ring-scale` | Büyüme halkalarının nominal aralığı, mm. Büyük değer daha seyrek halka üretir. |
| `--fiber-freq` | Milimetredeki ince lif sayısı. Büyük değer lifleri sıklaştırır. |

Bu sürüm `ultra25` klasörüne yazılır ve kaynak STL'lerin baskı yönünü korur. Meşe baskı dosyaları ayrı `oak_panels` klasöründedir. Her iki sürüm özgün düz modellerden başlar.

Varsayılan parametrelerle solda 7.506 üçgen 108.544'e, sağda 7.506 üçgen 108.570'e çıkar. Her kaynakta dış düz yama dışındaki 7.077 üçgen kayıt düzeyinde aynıdır. Her iki panelde sınır kutusu minimum ve maksimum noktaları özgün dosyayla birebir eşleşir. Yazılan STL yeniden açılarak doğrulanır. Önceki ve sonraki sınır koordinatları tam hassasiyetle `wood_displacement_report.json` içindedir.
