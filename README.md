# AetherMesh

Windows 10/11 için saf C++17, Win32, Direct2D, DirectWrite ve WASAPI loopback ile yazılmış yerel, hafif ve harici DLL gerektirmeyen canlı duvar kağıdı motoru.

## Özellikler

- **5 Yerleşik Prosedürel Sahne**:
  1. **Neon Ağ** — Parçacık ağı, dinamik bağlantılar, fare girdabı ve imleç izi
  2. **Ateşböcekleri** — Hilal ay, tepeler, bokeh ve derinlik katmanlı ateşböcekleri
  3. **Retro Gün Batımı** — Synthwave güneş, fraktal dağlar ve perspektif ızgara
  4. **Kuzey Işıkları** — Önbelleklenmiş (baked) gökyüzü/orman katmanı ve dalgalanan aurora perdeleri
  5. **Yağmurlu Şehir** — 3 katmanlı şehir silüeti, neon tabelalar, ıslak zemin yansımaları ve rüzgâr etkili yağmur
- **Tak-Çıkar Sahne Eklenti Sistemi (`scenes/*.dll`) + Canlı Ayarlar (`scenes/*.ini`)**:
  - Ana programı (`AetherMesh.exe`) yeniden derlemeden veya kapatmadan `scenes/` klasörüne yeni `.dll` sahneler ekleyebilir, güncelleyebilir veya silebilirsiniz (gölge kopya ile **Hot-Reload**).
  - Her eklentinin yanındaki `.ini` dosyasındaki renk, hız, boyut ve açı ayarları kaydedildiği anda **derlemesiz 0.5 sn içinde** masaüstüne yansır.
  - İlk örnek eklentiler:
    - **Kara Delik (`plugins/black_hole/` → `scenes/black_hole.dll` + `scenes/black_hole.ini`)** — Gargantua esintili kütleçekimsel merceklenme, Doppler parlaklığı ve canlı renk temaları.
    - **Kuantum Matrix (`plugins/quantum_matrix/` → `scenes/quantum_matrix.dll` + `scenes/quantum_matrix.ini`)** — GPU glif atlaslı, 3 derinlik katmanlı siber veri yağmuru, kuantum glitch ve canlı renk paletleri.
- **Ses Tepkili (WASAPI Loopback + FFT)** — 28 bantlı gerçek zamanlı ses spektrumu ve bas tepkili görsel efektler.
- **Akıllı Güç ve Kaynak Yönetimi** — Tam ekran/büyütülmüş pencere algılandığında otomatik duraklatma, bellek kırpma ve adaptif 30/60 FPS.
- **Windows 11 24H2+ & Klasik Masaüstü Desteği** — `Progman`/`WorkerW` katman yönetimi ve otomatik şeffaf görev çubuğu.

## Modüler Proje Yapısı

```text
├── src/
│   ├── sdk/
│   │   ├── aether_plugin.h         # Sürüm kontrollü kararlı C-ABI eklenti sözleşmesi
│   │   └── aether_plugin_helpers.h # Eklentiler için başlık-içi Direct2D/BakedLayer yardımcıları
│   ├── plugins/
│   │   ├── ini_config.{h,cpp}      # Sıfır-maliyetli dosya değişimi izleyen INI okuyucu
│   │   └── plugin_manager.{h,cpp}  # Gölge kopyalı hot-reload DLL yöneticisi
│   ├── core/
│   │   ├── common.h                # Ortak Win32/D2D yardımcıları, RNG, renk/tema tipleri
│   │   ├── theme.cpp               # Günün saatine göre tema interpolasyonu
│   │   └── diag.{h,cpp}            # Tanı günlükleri, bellek ölçümü, zamanlayıcı
│   ├── audio/
│   │   └── audio.{h,cpp}           # WASAPI loopback + Hann penceresi + 1024 noktalı FFT
│   ├── platform/
│   │   ├── desktop.{h,cpp}         # Progman/WorkerW, örtülme algılama, görev çubuğu
│   │   ├── config.{h,cpp}          # Kayıt defteri ayarları (SceneId) ve Windows başlangıç kaydı
│   │   └── tray.{h,cpp}            # Prosedürel tepsi simgesi ve bağlam menüsü
│   ├── render/
│   │   ├── renderer.{h,cpp}        # Direct2D hedefleri, GeometryRealization, BakedLayer, WIC PNG
│   │   └── hud.{h,cpp}             # Saat, tarih, saniye çubuğu ve ses spektrumu
│   ├── scenes/
│   │   ├── scene_base.h            # IScene arayüzü ve FrameState
│   │   ├── scene_engine.{h,cpp}    # Sahne yöneticisi (yerleşik + eklenti), ses/fare yumuşatma
│   │   ├── sky_helpers.{h,cpp}     # Yıldız alanı, kayan yıldız ve fraktal dağ sırtı
│   │   ├── neon_mesh.{h,cpp}       # Sahne 0: Neon Ağ
│   │   ├── fireflies.{h,cpp}       # Sahne 1: Ateşböcekleri
│   │   ├── synthwave.{h,cpp}       # Sahne 2: Retro Gün Batımı
│   │   ├── aurora.{h,cpp}          # Sahne 3: Kuzey Işıkları
│   │   └── rainy_city.{h,cpp}      # Sahne 4: Yağmurlu Şehir
│   └── app/
│       ├── app.{h,cpp}             # Pencere döngüsü, zamanlayıcılar, --exit ve --snap CLI
│       └── main.cpp                # wWinMain giriş noktası
├── plugins/
│   ├── black_hole/
│   │   └── black_hole.cpp          # Bağımsız eklenti: Kara Delik (Gargantua)
│   └── quantum_matrix/
│       └── quantum_matrix.cpp      # Bağımsız eklenti: Kuantum Matrix (Atlas veri yağmuru)
├── scenes/
│   ├── black_hole.ini              # Kara Delik canlı ayar dosyası (renk, hız, boyut, eğim)
│   └── quantum_matrix.ini          # Kuantum Matrix canlı ayar dosyası (renk, hız, yoğunluk, glitch)
├── build.ps1                       # Ana program + tüm eklentileri derler
├── build-plugin.ps1                # Yalnızca tek bir eklentiyi ~1.5 sn'de derler (hot-reload!)
└── Makefile                        # mingw32-make ile artımlı derleme
```

## Derleme

[LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`clang++`) gerektirir:

```powershell
# Ana program + tüm eklentiler (Release)
powershell -ExecutionPolicy Bypass -File .\build.ps1

# Yalnızca tek bir sahne eklentisini derle (AetherMesh.exe çalışırken canlı yenilenir!)
powershell -ExecutionPolicy Bypass -File .\build-plugin.ps1 black_hole

# Temiz derleme / Debug derleme
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Config Debug
```

## Çalıştırma, Önizleme ve Kapatma

- Uygulamayı başlatmak için `AetherMesh.exe` dosyasını çalıştırın; sistem tepsisine yerleşir.
- Tepsi menüsünden **Sahne → Sahneler klasörünü aç** ile `scenes/` klasörüne ulaşıp `.dll` eklenti veya `.ini` ayar dosyalarını düzenleyebilirsiniz.
- Çalışan örneği kapatmadan herhangi bir sahnenin 1920x1080 Direct2D önizlemesini almak için:
  ```powershell
  .\AetherMesh.exe --snap black_hole preview.png
  ```
- Çalışan örneği temiz kapatmak için:
  ```powershell
  .\AetherMesh.exe --exit
  ```
