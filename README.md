# AetherMesh

Windows 10/11 için saf C++17, Win32, Direct2D, DirectWrite ve WASAPI loopback ile yazılmış yerel, hafif, harici DLL gerektirmeyen **tak-çıkar (kaset/eklenti) canlı duvar kağıdı motoru**.

## Öne Çıkan Özellikler

- **Saf Eklenti (Kaset) Mimarisi (`scenes/*.dll` + `scenes/*.ini`)**:
  - `AetherMesh.exe` yalnızca hafif bir motordur; tüm **11 sahne** bağımsız `.dll` eklentisi olarak `scenes\` klasöründen gölge kopya ile (**Hot-Reload**) yüklenir.
  - Program çalışırken yeni `.dll` ekleyebilir, tek sahneyi ~1.5 sn'de güncelleyebilir veya beğenmediğiniz sahneyi silebilirsiniz.
  - Her sahnenin yanındaki `.ini` dosyasındaki renk/hız/boyut/yoğunluk ayarları kaydedildiği anda **derlemesiz 0.5 sn içinde** masaüstüne yansır.
- **Yerel Direct2D Galeri ve Ayarlar Arayüzü**:
  - Sistem tepsisi simgesine tek tıklayarak (veya sağ tık → **Galeri ve Ayarlar...**) açılır.
  - Tüm sahneler gerçek 16:9 Direct2D önizleme görselleriyle listelenir; sağ panelde seçili sahneye özel kaydırıcılar, aç/kapa anahtarları ve Windows renk seçici bulunur.
  - Pencere kapatıldığında tamamen yok edilir → **0 MB ekstra RAM / %0 CPU**.
- **11 Sahne Eklentisi**:
  1. `aurora` — **Kuzey Işıkları**
  2. `black_hole` — **Kara Delik** (Sıfır-`PushLayer`, Gargantua merceklenme & Doppler parlaklığı)
  3. `eclipse` — **Ses Tutulması** (Minimal OLED 28 bant simetrik ses halkası)
  4. `fireflies` — **Ateşböcekleri**
  5. `neon_mesh` — **Neon Ağ**
  6. `ocean` — **Derin Okyanus** (Biyolüminesans denizanaları ve kostik ışık hüzmeleri)
  7. `quantum_matrix` — **Kuantum Matrix** (GPU glif atlaslı, 3 katmanlı siber veri yağmuru)
  8. `rainy_city` — **Yağmurlu Şehir**
  9. `sakura` — **Gece Sakurası** (Fraktal kiraz dalı, dolunay yansıması ve 3B yapraklar)
  10. `silk_waves` — **Sıvı İpek** (Katmanlı neon dalga şeritleri)
  11. `synthwave` — **Retro Gün Batımı**
  12. `escher_citadel` — **İmkânsız Mimari** (Escher: sonsuz merdiven, yukarı akan su, denizde gündüz yansıması; açılışta bir kez ışın izlemeyle fırınlanır)
- **Ses Tepkili (WASAPI Loopback + FFT)** — 28 bantlı gerçek zamanlı ses spektrumu ve bas tepkisi.
- **Akıllı Güç Yönetimi** — Tam ekran/büyütülmüş pencere algılandığında otomatik duraklatma (%0 CPU, %0 GPU, ~2–4 MB RAM).

## Proje Yapısı

```text
├── src/
│   ├── sdk/
│   │   ├── aether_plugin.h         # Sürüm kontrollü C-ABI eklenti sözleşmesi (v1)
│   │   ├── aether_plugin_helpers.h # Başlık-içi Direct2D / BakedLayer yardımcıları
│   │   └── aether_sky_helpers.h    # Ortak yıldız alanı, kayan yıldız ve fraktal dağ yardımcıları
│   ├── plugins/
│   │   ├── ini_config.{h,cpp}      # Canlı okuma/yazma destekli sıralı INI yöneticisi
│   │   └── plugin_manager.{h,cpp}  # Gölge kopyalı hot-reload DLL yöneticisi
│   ├── ui/
│   │   └── settings_gui.{h,cpp}    # Yerel Direct2D Galeri, küçük resim önbelleği ve ayar paneli
│   ├── core/                       # Ortak tipler, tema interpolasyonu, tanı kayıtları
│   ├── audio/                      # WASAPI loopback + 1024 noktalı FFT
│   ├── platform/                   # Progman/WorkerW (24H2+), kayıt defteri, tepsi simgesi
│   ├── render/                     # Direct2D hedef/WIC yöneticisi ve saat/spektrum HUD
│   ├── scenes/                     # IScene arayüzü ve saf eklenti motoru (SceneEngine)
│   └── app/                        # Pencere döngüsü, CLI (--gui, --snap, --thumbs, --exit)
├── plugins/<sahne>/                # 11 bağımsız sahne eklentisi kaynak kodu
├── scenes/                         # Derlenmiş .dll eklentileri ve canlı .ini ayar dosyaları
├── build.ps1                       # Ana program + tüm eklentileri derler
├── build-plugin.ps1                # Yalnızca tek bir eklentiyi ~1.5 sn'de derler (hot-reload!)
└── Makefile                        # mingw32-make ile artımlı derleme
```

## Derleme ve Kullanım

[LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) (`clang++`) gerektirir:

```powershell
# Ana program + tüm 11 eklenti
powershell -ExecutionPolicy Bypass -File .\build.ps1

# Tek bir eklentiyi derle (AetherMesh çalışırken canlı yenilenir!)
powershell -ExecutionPolicy Bypass -File .\build-plugin.ps1 black_hole

# Arayüzü doğrudan aç / önizleme al / temiz kapat
.\AetherMesh.exe --gui
.\AetherMesh.exe --snap ocean preview.png
.\AetherMesh.exe --thumbs-all
.\AetherMesh.exe --exit
```
