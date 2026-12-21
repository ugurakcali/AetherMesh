AetherMesh — Deneysel / Ağır Sahneler (RTX 4060, 1080p, DXGI Flip-Model, P8)
==========================================================================
Bu 3 sahne yüksek GPU kullanımı nedeniyle ana galeriden ayrıldı:

- black_hole : %5.55 3D GPU (83.6 MB) — Dev döndürülmüş disk dokuları + roundCap yaylar
- aurora     : %5.66 3D GPU (74.9 MB) — Her kare 3 PathGeometry + 300 dikey FillRectangle
- silk_waves : %10.34 3D GPU (73.9 MB) — Her kare 10 PathGeometry + 18 px kalın eğri stroke

Bir sahneyi geri almak için hem .dll hem .ini dosyasını bir üst klasöre (scenes\) taşıyın;
AetherMesh çalışırken otomatik algılar ve build-plugin.ps1 da artık çıktıyı doğru klasöre yazar.
