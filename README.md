# AetherMesh

Windows 10/11 için saf C++17, Win32, Direct2D, DirectWrite ve WASAPI loopback ile yazılmış yerel, hafif ve harici DLL gerektirmeyen canlı duvar kağıdı motoru.

## Özellikler

- **5 Prosedürel Sahne**:
  1. **Neon Ağ** — Parçacık ağı, dinamik bağlantılar, fare girdabı ve imleç izi
  2. **Ateşböcekleri** — Hilal ay, tepeler, bokeh ve derinlik katmanlı ateşböcekleri
  3. **Retro Gün Batımı** — Synthwave güneş, fraktal dağlar ve perspektif ızgara
  4. **Kuzey Işıkları** — Önbelleklenmiş (baked) gökyüzü/orman katmanı ve dalgalanan aurora perdeleri
  5. **Yağmurlu Şehir** — 3 katmanlı şehir silüeti, neon tabelalar, ıslak zemin yansımaları ve rüzgâr etkili yağmur
- **Ses Tepkili (WASAPI Loopback + FFT)** — 28 bantlı gerçek zamanlı ses spektrumu ve bas tepkili görsel efektler
- **Akıllı Güç ve Kaynak Yönetimi** — Tam ekran/büyütülmüş pencere algılandığında otomatik duraklatma, bellek kırpma ve adaptif 30/60 FPS
- **Windows 11 24H2+ & Klasik Masaüstü Desteği** — `Progman`/`WorkerW` katman yönetimi ve otomatik şeffaf görev çubuğu
- **Saat & Tarih HUD** — Günün saatine göre değişen renk teması, Türkçe tarih/saat gösterimi ve saniye ilerleme çubuğu

## Modüler Proje Yapısı

Her alt sistem, bağımsız olarak profil çıkarılabilmesi ve optimize edilebilmesi için ayrı modüllere ayrılmıştır:

```text
src/
├── core/
│   ├── common.h           # Ortak Win32/D2D yardımcıları, xorshift32 RNG, renk/tema tipleri
│   ├── theme.cpp          # Günün saatine göre yumuşak tema interpolasyonu
│   └── diag.{h,cpp}       # Tanı günlükleri, bellek ölçümü, yüksek çözünürlüklü zamanlayıcı
├── audio/
│   └── audio.{h,cpp}      # WASAPI loopback yakalama, Hann penceresi ve 1024 noktalı FFT
├── platform/
│   ├── desktop.{h,cpp}    # Progman/WorkerW (24H2+ ve klasik), pencere örtülme algılama, görev çubuğu
│   ├── config.{h,cpp}     # Kayıt defteri ayarları ve Windows başlangıç kaydı
│   └── tray.{h,cpp}       # Prosedürel sistem tepsisi simgesi ve bağlam menüsü
├── render/
│   ├── renderer.{h,cpp}   # Direct2D hedefleri, GeometryRealization, BakedLayer, WIC PNG çıktısı
│   └── hud.{h,cpp}        # Saat, tarih, saniye çubuğu ve ses spektrumu çizimi
├── scenes/
│   ├── scene_base.h       # IScene arayüzü ve FrameState
│   ├── scene_engine.{h,cpp} # Sahne yönetimi, ses/fare yumuşatma, geçiş efektleri
│   ├── sky_helpers.{h,cpp}# Yıldız alanı, kayan yıldız ve fraktal dağ sırtı oluşturucu
│   ├── neon_mesh.{h,cpp}  # Sahne 0: Neon Ağ
│   ├── fireflies.{h,cpp}  # Sahne 1: Ateşböcekleri
│   ├── synthwave.{h,cpp}  # Sahne 2: Retro Gün Batımı
│   ├── aurora.{h,cpp}     # Sahne 3: Kuzey Işıkları
│   └── rainy_city.{h,cpp} # Sahne 4: Yağmurlu Şehir
└── app/
    ├── app.{h,cpp}        # Pencere döngüsü, zamanlayıcılar, yaşam döngüsü ve tanı akışı
    └── main.cpp           # wWinMain giriş noktası
```

## Derleme

[LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`clang++`) gerektirir:

```powershell
# Release derleme (varsayılan)
powershell -ExecutionPolicy Bypass -File .\build.ps1

# Temiz derleme
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Clean

# Debug derleme
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Config Debug
```

Alternatif olarak `mingw32-make` ile de derlenebilir:

```powershell
mingw32-make -j
```

## Çalıştırma ve Kapatma

- Uygulamayı başlatmak için `AetherMesh.exe` dosyasını çalıştırın; sistem tepsisine yerleşir.
- Çalışan örneği komut satırından temiz kapatmak için:
  ```powershell
  .\AetherMesh.exe --exit
  ```

## Tanı (Diagnostik) Bayrak Dosyaları

`AetherMesh.exe` ile aynı klasöre boş bayrak dosyaları bırakarak performans analizi yapılabilir:

- `AetherMesh.diag` — `AetherMesh.log` dosyasına FPS, kare süresi ve bellek kaydı açar
- `AetherMesh.forcerun` — Masaüstü örtülüyken bile çizimi sürdürür
- `AetherMesh.lively` — Adaptif FPS yerine sürekli 60 FPS zorlar
- `AetherMesh.half` — Yarım çözünürlükte (`renderK = 0.5`) çizer
- `AetherMesh.snap` / `AetherMesh.snapall` — Aktif sahnenin veya tüm sahnelerin WIC PNG görüntüsünü kaydeder
