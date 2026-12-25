#pragma once

// İmkânsız Mimari — yapının kendisi. Bütün ölçüler "birim" cinsindendir (bir insan ≈ 0.8 birim).

#include "escher_render.h"

namespace Escher
{
    constexpr uint8_t W_MAIN = 1, W_NEAR = 2, W_FAR = 4, W_COURT = 8;

    // ── Sonsuz merdiven ──
    // Kare biçiminde dönen dört kol hep yukarı çıkar: 10+10+3+3 basamak = kRise. Uzun kollar kısa kollardan
    // tam kRise kadar uzundur; bitiş (k,k,k) ötededir ve ekranda başlangıcın üstüne oturur.
    constexpr float kStep = 0.15f;
    constexpr int kLongN = 10, kShortN = 3;
    constexpr float kRise = kStep * (2 * kLongN + 2 * kShortN);
    constexpr float kLong = 6.1f, kShort = kLong - kRise;
    constexpr float kWalk = 1.0f, kHalf = kWalk * 0.5f;
    constexpr float kRingZ = 4.7f;             // başlangıç sahanlığının denizden yüksekliği
    constexpr float kCourtZ = kRingZ - 1.35f;  // iç avlu zemini
    constexpr float kLoop = 2.f * (kLong + kShort);

    // Merdiven üzerinde s uzaklığındaki nokta; dir: yürüme yönü (0:+u 1:+v 2:-u 3:-v)
    inline V3 RingPoint(float s, int& dir)
    {
        s -= floorf(s / kLoop) * kLoop;
        const float len[4] = { kLong, kLong, kShort, kShort };
        const int n[4] = { kLongN, kLongN, kShortN, kShortN };
        V3 p = { 0.f, 0.f, kRingZ };
        for (int i = 0; i < 4; i++)
        {
            float l = len[i];
            const float du = i == 0 ? 1.f : (i == 2 ? -1.f : 0.f), dv = i == 1 ? 1.f : (i == 3 ? -1.f : 0.f);
            if (s <= l || i == 3)
            {
                dir = i;
                float run = (l - kWalk) / static_cast<float>(n[i] - 1);
                float x = (s - kHalf) / run + 1.f; // 1: ilk basamağın rıhtı
                float k = floorf(x);
                float f = x - k;
                // ayak basamağa değmeden az önce yükselir
                float z = Clamp(k + Smooth(0.62f, 1.f, f), 0.f, static_cast<float>(n[i]));
                p.x += du * s;
                p.y += dv * s;
                p.z += z * kStep;
                return p;
            }
            s -= l;
            p.x += du * l;
            p.y += dv * l;
            p.z += static_cast<float>(n[i]) * kStep;
        }
        return p;
    }

    // ── Yukarı akan su (Penrose üçgeni) ──
    constexpr float kTri = 4.6f;                      // kol uzunluğu
    constexpr V3 kPool = { 1.30f, 7.90f, 1.75f };     // suyun döküldüğü havuz (kanal su düzeyi)
    constexpr float kBeam = 0.48f, kBeamH = 0.52f;    // kanal yarı genişliği ve kiriş kalınlığı
    constexpr float kLip = 0.34f;                     // şelalenin duvardan uzaklığı
    constexpr float kFall = 0.30f;                    // şelalenin yarı genişliği

    struct Builder
    {
        Scene& sc;
        uint8_t world = W_MAIN;
        uint8_t front = 0;

        Prim& Box(float u0, float v0, float z0, float u1, float v1, float z1, Mat m = M_STONE)
        {
            Prim& p = sc.Box(u0, v0, z0, u1, v1, z1, m);
            p.world = world;
            p.front = front;
            return p;
        }
        // taban + gövde + başlık
        void Column(V3 c, float r, float h, Mat m = M_TRIM)
        {
            static const float prof[][2] = { { 1.55f, 0.f }, { 1.55f, 0.05f }, { 1.15f, 0.09f }, { 1.0f, 0.12f }, { 0.94f, 0.5f }, { 0.84f, 0.88f }, { 1.0f, 0.91f }, { 1.45f, 0.96f }, { 1.45f, 1.f } };
            sc.Lathe(c, prof, 9, r, h, m, world, front);
        }
        void Dome(V3 c, float r, float h, Mat m = M_ROOF)
        {
            static const float prof[][2] = {
                { 1.00f, 0.00f }, { 1.045f, 0.08f }, { 1.05f, 0.17f }, { 1.01f, 0.27f }, { 0.92f, 0.38f }, { 0.78f, 0.49f },
                { 0.60f, 0.60f }, { 0.42f, 0.70f }, { 0.26f, 0.79f }, { 0.13f, 0.88f }, { 0.05f, 0.95f }, { 0.02f, 1.00f } };
            sc.Lathe(c, prof, 12, r, h, m, world, front);
        }
        void Finial(V3 c, float s)
        {
            Prim& a = sc.Cone(c, 0.035f * s, 0.02f * s, 0.75f * s, M_GOLD); a.world = world; a.front = front;
            Prim& b = sc.Ball({ c.x, c.y, c.z + 0.20f * s }, 0.105f * s, M_GOLD); b.world = world; b.front = front;
            Prim& d = sc.Ball({ c.x, c.y, c.z + 0.46f * s }, 0.065f * s, M_GOLD); d.world = world; d.front = front;
        }
        void LampPost(V3 c, float h, float bright)
        {
            Prim& a = sc.Cone(c, 0.055f, 0.035f, h, M_DARK); a.world = world; a.front = front;
            Prim& b = sc.Ball({ c.x, c.y, c.z + h + 0.08f }, 0.10f, M_GLOW); b.world = world; b.front = front;
            sc.Light({ c.x, c.y, c.z + h + 0.12f }, V3{ 1.f, 0.60f, 0.26f } * (0.55f * bright), 3.2f, world);
        }

        void Ring()
        {
            const float w = kHalf;
            const float len[4] = { kLong, kLong, kShort, kShort };
            const int n[4] = { kLongN, kLongN, kShortN, kShortN };
            V3 p = { 0.f, 0.f, kRingZ };
            for (int i = 0; i < 4; i++)
            {
                const float du = i == 0 ? 1.f : (i == 2 ? -1.f : 0.f), dv = i == 1 ? 1.f : (i == 3 ? -1.f : 0.f);
                world = i == 3 ? W_NEAR : (i == 0 ? W_COURT : W_MAIN);
                // kolun duvarı nereye kadar iner: arka kollar avluya, ön kollar cephe duvarına
                float foot = i == 3 ? kCourtZ + kRise : (i == 0 ? kCourtZ - 0.5f : (i == 1 ? 5.35f : 7.05f));
                float cap = 0.17f;
                auto slab = [&](float a0, float a1, float top, uint8_t seam) {
                    float u0 = p.x + (du != 0.f ? fminf(du * a0, du * a1) : -w), u1 = p.x + (du != 0.f ? fmaxf(du * a0, du * a1) : w);
                    float v0 = p.y + (dv != 0.f ? fminf(dv * a0, dv * a1) : -w), v1 = p.y + (dv != 0.f ? fmaxf(dv * a0, dv * a1) : w);
                    Prim& c = Box(u0 - (dv != 0.f ? 0.045f : 0.f), v0 - (du != 0.f ? 0.045f : 0.f), top - cap, u1 + (dv != 0.f ? 0.045f : 0.f), v1 + (du != 0.f ? 0.045f : 0.f), top, M_TRIM);
                    c.seam = 0;
                    c.plain = 1;
                    Prim& b = Box(u0, v0, foot, u1, v1, top - cap);
                    b.seam = seam;
                };
                slab(-w, w, p.z, 1); // sahanlık
                float run = (len[i] - kWalk) / static_cast<float>(n[i] - 1);
                for (int k = 1; k < n[i]; k++)
                    slab(w + run * static_cast<float>(k - 1), w + run * static_cast<float>(k), p.z + static_cast<float>(k) * kStep, 1);
                p.x += du * len[i];
                p.y += dv * len[i];
                p.z += static_cast<float>(n[i]) * kStep;
            }
            world = W_MAIN;
        }

        // Ön iki cephe: merdiven duvarının önüne giydirilen kemerli dış kabuk
        void Facades()
        {
            const float U = kLong + kHalf, V = kLong + kHalf; // cephe düzlemleri
            const float u0 = kRise - kHalf, v0 = -kHalf;
            world = W_MAIN;
            // sağ cephe (+u): altta yüksek kemer dizisi, üstte pencereler
            {
                float x = U + 0.42f;
                Box(U - 0.6f, v0, 0.f, x, V + 0.42f, 3.30f);
                const float c[4] = { 0.72f, 2.30f, 3.88f, 5.46f };
                for (int i = 0; i < 4; i++) sc.AddCut(0, U - 0.30f, x + 1.f, c[i], 0.52f, 0.46f, 1.95f, 1.35f, i == 1 ? 1.f : 0.85f);
                Box(U - 0.6f, v0 - 0.08f, 3.30f, x + 0.10f, V + 0.52f, 3.46f, M_TRIM).plain = 1;
                Box(U - 0.6f, v0, 3.46f, U + 0.02f, V + 0.02f, 5.35f);
                for (int i = 0; i < 6; i++) sc.AddCut(0, U - 0.22f, U + 1.f, 0.45f + 1.06f * static_cast<float>(i), 0.21f, 3.95f, 4.55f, 1.f, (i * 7 + 2) % 3 ? 1.f : 0.f);
                Box(U - 0.4f, V - 1.05f, 5.35f, U, V - 0.4f, 7.05f).seam = 1;
                Box(U - 0.02f, v0 - 0.04f, 5.35f, U + 0.09f, V, 5.47f, M_TRIM).plain = 1;
            }
            // sol cephe (+v): büyük kapı ve üstünde ince uzun pencere
            {
                float y = V + 0.42f;
                Box(u0 - 0.05f, V - 0.6f, 0.f, U + 0.42f, y, 3.30f);
                sc.AddCut(1, V - 0.45f, y + 1.f, 5.0f, 0.72f, 0.46f, 1.75f, 1.45f, 1.f);
                Box(u0 - 0.13f, V - 0.6f, 3.30f, U + 0.52f, y + 0.10f, 3.46f, M_TRIM).plain = 1;
                Box(u0, V - 0.6f, 3.46f, U + 0.02f, V + 0.02f, 7.05f);
                sc.AddCut(1, V - 0.25f, V + 1.f, 4.02f, 0.23f, 4.05f, 5.75f, 1.3f, 1.f);
                sc.AddCut(1, V - 0.25f, V + 1.f, 4.72f, 0.23f, 4.05f, 6.05f, 1.3f, 1.f);
                sc.AddCut(1, V - 0.25f, V + 1.f, 5.42f, 0.23f, 4.05f, 5.75f, 1.3f, 1.f);
                Box(u0 - 0.06f, V - 0.02f, 7.05f, U, V + 0.09f, 7.17f, M_TRIM).plain = 1;
            }
            for (int i = 0; i < 4; i++) sc.Light({ U + 0.55f, 0.72f + 1.58f * static_cast<float>(i), 1.0f }, V3{ 1.f, 0.58f, 0.24f } * 0.75f, 2.6f, W_MAIN);
            sc.Light({ 5.0f, V + 0.62f, 1.1f }, V3{ 1.f, 0.58f, 0.24f } * 1.1f, 3.2f, W_MAIN);
        }

        // Avlu, sol teras ve avludan yükselen fener köşkü
        void Court()
        {
            const float a = kHalf, b = kLong - kHalf;
            world = W_MAIN | W_COURT;
            Box(a, a, 0.f, b, b, kCourtZ).plain = 0;
            // sol terasın ön yüzü
            world = W_MAIN;
            Box(a - 0.12f, b, 0.f, kRise - kHalf, b + 0.35f, 2.55f);
            sc.AddCut(1, b - 0.1f, b + 1.f, 1.15f, 0.42f, 0.46f, 1.40f, 1.3f, 0.9f);
            sc.AddCut(1, b - 0.1f, b + 1.f, 2.45f, 0.42f, 0.46f, 1.40f, 1.3f, 0.9f);
            Box(a - 0.20f, a, kCourtZ - 0.02f, kRise - kHalf, b + 0.14f, kCourtZ + 0.10f, M_TRIM).plain = 1;

            // terastan yükselen fener kulesi
            world = W_MAIN;
            {
                V3 c = { 1.55f, 4.55f, kCourtZ };
                float t = 0.86f;
                Box(c.x - t - 0.14f, c.y - t - 0.14f, c.z, c.x + t + 0.14f, c.y + t + 0.14f, c.z + 0.42f, M_TRIM).plain = 1;
                Box(c.x - t, c.y - t, c.z, c.x + t, c.y + t, c.z + 5.4f);
                sc.AddCut(1, c.y + t - 0.2f, c.y + t + 1.f, c.x, 0.30f, c.z + 0.42f, c.z + 1.35f, 1.3f, 1.f);
                sc.AddCut(1, c.y + t - 0.2f, c.y + t + 1.f, c.x, 0.20f, c.z + 2.15f, c.z + 2.95f, 1.3f, 1.f);
                sc.AddCut(1, c.y + t - 0.2f, c.y + t + 1.f, c.x, 0.20f, c.z + 3.85f, c.z + 4.6f, 1.3f, 1.f);
                sc.AddCut(0, c.x + t - 0.2f, c.x + t + 1.f, c.y, 0.20f, c.z + 3.85f, c.z + 4.6f, 1.3f, 1.f);
                float z = c.z + 5.4f;
                Box(c.x - t - 0.10f, c.y - t - 0.10f, z, c.x + t + 0.10f, c.y + t + 0.10f, z + 0.14f, M_TRIM).plain = 1;
                Box(c.x - t - 0.20f, c.y - t - 0.20f, z + 0.14f, c.x + t + 0.20f, c.y + t + 0.20f, z + 0.30f, M_TRIM).plain = 1;
                z += 0.30f;
                for (int i = 0; i < 4; i++) Column({ c.x + (i & 1 ? 0.72f : -0.72f), c.y + (i & 2 ? 0.72f : -0.72f), z }, 0.10f, 1.45f);
                Prim& g = sc.Ball({ c.x, c.y, z + 0.66f }, 0.34f, M_GLOW); g.world = world;
                sc.Light({ c.x, c.y, z + 0.66f }, V3{ 1.f, 0.62f, 0.28f } * 2.2f, 6.0f, world);
                z += 1.45f;
                Box(c.x - t - 0.06f, c.y - t - 0.06f, z, c.x + t + 0.06f, c.y + t + 0.06f, z + 0.20f, M_TRIM).plain = 1;
                z += 0.20f;
                Dome({ c.x, c.y, z }, 0.80f, 1.65f);
                Finial({ c.x, c.y, z + 1.58f }, 1.1f);
            }
            // avlunun içi: ışıklı havuz
            world = W_COURT | W_MAIN;
            sc.Light({ 2.6f, 2.4f, kCourtZ + 0.9f }, V3{ 1.f, 0.58f, 0.24f } * 2.6f, 5.f, world);
        }

        // Kanal: taş kiriş, iki yanda alçak duvar, ortada su
        void Channel(float u0, float v0, float u1, float v1, float z, int axis, uint8_t hide, bool wallLo, bool wallHi)
        {
            Prim& b = Box(u0, v0, z - kBeamH, u1, v1, z - 0.03f, M_STONE); b.hide = hide;
            Prim& wtr = Box(axis == 0 ? u0 : u0 + 0.14f, axis == 0 ? v0 + 0.14f : v0, z - 0.04f, axis == 0 ? u1 : u1 - 0.14f, axis == 0 ? v1 - 0.14f : v1, z - 0.02f, M_WATER);
            wtr.plain = 1; wtr.hide = hide;
            for (int s = 0; s < 2; s++)
            {
                if (s ? !wallHi : !wallLo) continue;
                Prim& c = axis == 0 ? Box(u0, s ? v1 - 0.15f : v0, z - 0.03f, u1, s ? v1 : v0 + 0.15f, z + 0.10f, M_TRIM)
                                    : Box(s ? u1 - 0.15f : u0, v0, z - 0.03f, s ? u1 : u0 + 0.15f, v1, z + 0.10f, M_TRIM);
                c.plain = 1;
                c.hide = hide;
            }
        }

        void Aqueduct()
        {
            const V3 b = kPool;
            const float w = kBeam, L = kTri;
            // 1. kol: havuzdan uzağa (-u)
            world = W_NEAR;
            Channel(b.x - L - w, b.y - w, b.x - w, b.y + w, b.z, 0, 0, true, true);
            // havuz: kulenin ayağını iki yandan sarar
            {
                const float u0 = b.x - w, u1 = b.x + w + kLip + 0.62f, v0 = b.y - w, v1 = b.y + w + 0.62f;
                Box(u0 - 0.12f, v0 - 0.12f, 0.f, u1 + 0.10f, v1 + 0.10f, b.z - 0.34f);
                sc.AddCut(1, v1 - 0.12f, v1 + 1.f, b.x + 0.05f, 0.32f, 0.46f, 0.92f, 1.f, 0.9f);
                sc.AddCut(0, u1 - 0.12f, u1 + 1.f, b.y + 0.3f, 0.30f, 0.46f, 0.92f, 1.f, 0.9f);
                Box(u0 - 0.20f, v0 - 0.20f, b.z - 0.34f, u1 + 0.18f, v1 + 0.18f, b.z - 0.06f, M_TRIM).plain = 1;
                Box(u0, v0, b.z - 0.07f, u1, v1, b.z - 0.02f, M_WATER).plain = 1;
                Box(u0 - 0.20f, v1, b.z - 0.1f, u1 + 0.18f, v1 + 0.18f, b.z + 0.10f, M_TRIM).plain = 1;
                Box(u1, v0 - 0.20f, b.z - 0.1f, u1 + 0.18f, v1 + 0.18f, b.z + 0.10f, M_TRIM).plain = 1;
                Box(u0 - 0.20f, b.y + w, b.z - 0.1f, u0, v1 + 0.18f, b.z + 0.10f, M_TRIM).plain = 1;
                sc.Light({ b.x + 0.05f, v1 + 0.4f, 0.8f }, V3{ 1.f, 0.58f, 0.24f } * 0.5f, 2.f, W_NEAR | W_MAIN);
            }

            // düşey kol: havuzdan yükselen kule
            Box(b.x - w, b.y - w, b.z - 0.1f, b.x + w, b.y + w, b.z + L - kBeamH);
            sc.AddCut(1, b.y + w - 0.16f, b.y + w + 1.f, b.x, 0.20f, b.z + 1.0f, b.z + 1.75f, 1.3f, 1.f);
            sc.AddCut(1, b.y + w - 0.16f, b.y + w + 1.f, b.x, 0.20f, b.z + 2.45f, b.z + 3.1f, 1.3f, 1.f);

            // 2. kolun yakın ucu: kulenin tepesi. Kesik yüzü (+v) gizlidir, gerisi uzaktaki parçadan görünür.
            const float cut = 1.95f;
            Channel(b.x - w, b.y - w, b.x + w, b.y + cut, b.z + L, 1, F_PY, true, false);
            const size_t from = sc.prims.size() - 3;
            // sağ korkuluk: suyun döküldüğü yerde açıktır
            for (int i = 0; i < 2; i++)
            {
                Prim& c = Box(b.x + w - 0.15f, i ? b.y + kFall : b.y - w, b.z + L - 0.03f, b.x + w, i ? b.y + cut : b.y - kFall, b.z + L + 0.10f, M_TRIM);
                c.plain = 1;
                c.hide = F_PY;
            }
            Box(b.x + w - 0.16f, b.y - kFall, b.z + L - 0.04f, b.x + w + 0.10f, b.y + kFall, b.z + L - 0.02f, M_WATER).plain = 1;
            sc.gates.push_back({ 1, b.y + cut, { b.x - w, 0.f, b.z + L - kBeamH }, { b.x + w, 0.f, b.z + L + 0.10f }, 0.15f, b.z + L - 0.02f });
            for (size_t i = from; i < sc.prims.size(); i++) sc.prims[i].gate = 0;

            

            // 2. kol: gerçekte havuzla aynı düzeyde, köşeden geriye (-v) gider
            world = W_FAR;
            Channel(b.x - L - w, b.y - L + cut, b.x - L + w, b.y - w, b.z, 1, 16 << 1, true, true);
            // köşe
            world = W_NEAR | W_FAR;
            {
                float cx = b.x - L, cy = b.y;
                Box(cx - w - 0.10f, cy - w - 0.10f, 0.f, cx + w + 0.10f, cy + w + 0.10f, b.z - kBeamH);
                sc.AddCut(1, cy + w - 0.12f, cy + w + 1.f, cx, 0.28f, 0.46f, 0.80f, 1.f, 0.9f);
                Box(cx - w - 0.03f, cy + w - 0.15f, b.z - kBeamH, cx + w + 0.03f, cy + w + 0.03f, b.z + 0.10f, M_TRIM).plain = 1;
                Box(cx - w - 0.03f, cy - w - 0.03f, b.z - kBeamH, cx - w + 0.15f, cy + w + 0.03f, b.z + 0.10f, M_TRIM).plain = 1;
            }
            world = W_MAIN;
        }

        void Cypress(V3 c, float h)
        {
            static const float prof[][2] = { { 0.10f, 0.f }, { 0.11f, 0.08f }, { 0.75f, 0.09f }, { 0.96f, 0.18f }, { 1.0f, 0.30f }, { 0.90f, 0.48f }, { 0.66f, 0.68f }, { 0.36f, 0.86f }, { 0.02f, 1.f } };
            sc.Lathe(c, prof, 9, h * 0.17f, h, M_LEAF, world, front);
        }

        // Escher'in "Şelale"sindeki üç küp bileşimi: birbirine 45° dönük üç küp
        void ThreeCubes(V3 c, float s, float turn)
        {
            const float q = 0.70710678f;
            for (int a = 0; a < 3; a++)
            {
                Plane pl[6];
                int k = 0;
                for (int i = 0; i < 3; i++)
                    for (int sgn = -1; sgn <= 1; sgn += 2)
                    {
                        V3 n;
                        if (i == a) At(n, a) = static_cast<float>(sgn);
                        else
                        {
                            int b1 = (a + 1) % 3, b2 = (a + 2) % 3;
                            At(n, b1) = q * static_cast<float>(sgn);
                            At(n, b2) = q * static_cast<float>(sgn) * (i == b1 ? 1.f : -1.f);
                        }
                        pl[k++] = { { n.x * cosf(turn) - n.y * sinf(turn), n.x * sinf(turn) + n.y * cosf(turn), n.z }, s };
                    }
                Prim& p = sc.Poly(c, s * 1.7321f, pl, 6, M_GOLD);
                p.world = world;
                p.front = front;
            }
        }

        void Garden()
        {
            world = W_MAIN | W_NEAR;
            Cypress({ 2.95f, 6.95f, 0.44f }, 2.3f);
            Cypress({ 3.70f, 7.20f, 0.44f }, 1.6f);
            Cypress({ 6.65f, 7.20f, 0.44f }, 1.7f);
            world = W_MAIN;
            const V3 post[4] = { { -0.40f, -0.40f, kRingZ }, { kLong + 0.40f, -0.40f, kRingZ + 1.5f }, { kLong - 0.40f, kLong - 0.40f, kRingZ + 3.f }, { kRise - 0.40f, kLong + 0.40f, kRingZ + 3.45f } };
            for (int i = 0; i < 4; i++) LampPost(post[i], 0.62f, 1.f);
        }

        void Quay()
        {
            world = W_MAIN | W_NEAR | W_FAR;
            // sudan yükselen iki basamaklı rıhtım
            const float e = kLong + 1.35f;
            Box(-0.55f, -1.0f, 0.f, e + 0.38f, e + 0.38f, 0.22f, M_TRIM);
            Box(-0.25f, -1.0f, 0.22f, e, e, 0.44f, M_TRIM);
            const float pu = kPool.x + kBeam + kLip + 1.0f, pv = kPool.y + kBeam + 1.05f;
            Box(kPool.x - kBeam - 0.85f, kLong + 0.3f, 0.f, pu + 0.38f, pv + 0.38f, 0.22f, M_TRIM);
            Box(kPool.x - kBeam - 0.47f, kLong + 0.3f, 0.22f, pu, pv, 0.44f, M_TRIM);
            // köşe ayağı kendi başına suda durur
            const float cx = kPool.x - kTri, cy = kPool.y, r = kBeam + 0.42f;
            Box(cx - r, cy - r, 0.f, cx + r, cy + r, 0.26f, M_TRIM);
            // kapının önünde suya inen merdiven
            for (int i = 0; i < 4; i++)
                Box(4.15f, e + 0.1f, 0.f, 5.85f, e + 0.62f + 0.26f * static_cast<float>(i), 0.40f - 0.10f * static_cast<float>(i), M_TRIM).plain = 1;
            world = W_MAIN;
        }
    };

    // Pelerinli, elinde fener taşıyan küçük yürüyüşçü. dir: baktığı yön, phase: adım evresi 0..1
    inline void BuildWalker(Scene& sc, int dir, float phase, bool lantern)
    {
        const float du = dir == 0 ? 1.f : (dir == 2 ? -1.f : 0.f), dv = dir == 1 ? 1.f : (dir == 3 ? -1.f : 0.f);
        const float a = sinf(phase * 6.2831853f);
        const float bob = 0.020f * fabsf(cosf(phase * 6.2831853f));
        for (int i = 0; i < 2; i++)
        {
            float s = i ? 1.f : -1.f, f = a * s * 0.115f;
            float x = du * f - dv * 0.050f * s, y = dv * f + du * 0.050f * s;
            sc.Cone({ x, y, fmaxf(0.f, a * s * 0.04f) }, 0.042f, 0.052f, 0.30f, M_DARK);
        }
        static const float cloak[][2] = { { 0.150f, 0.f }, { 0.152f, 0.05f }, { 0.128f, 0.18f }, { 0.112f, 0.30f }, { 0.118f, 0.38f }, { 0.095f, 0.43f }, { 0.045f, 0.46f } };
        sc.Lathe({ du * 0.01f, dv * 0.01f, 0.20f + bob }, cloak, 7, 1.f, 1.f, M_CLOAK, 1, 0);
        V3 head = { du * 0.035f, dv * 0.035f, 0.735f + bob };
        sc.Ball({ head.x + du * 0.030f, head.y + dv * 0.030f, head.z - 0.008f }, 0.074f, M_SKIN);
        sc.Ball({ head.x - du * 0.012f, head.y - dv * 0.012f, head.z + 0.012f }, 0.084f, M_CLOAK);
        sc.Cone({ head.x - du * 0.045f, head.y - dv * 0.045f, head.z + 0.050f }, 0.062f, 0.004f, 0.10f, M_CLOAK);
        // feneri tutan kol
        sc.Ball({ du * 0.12f - dv * 0.10f, dv * 0.12f + du * 0.10f, 0.52f + bob }, 0.040f, M_CLOAK);
        sc.Ball({ du * 0.20f - dv * 0.10f, dv * 0.20f + du * 0.10f, 0.51f + bob }, 0.032f, M_SKIN);
        if (lantern)
        {
            V3 h = { du * 0.23f - dv * 0.10f, dv * 0.23f + du * 0.10f, 0.40f + bob + a * 0.012f };
            sc.Cone({ h.x, h.y, h.z - 0.055f }, 0.045f, 0.055f, 0.11f, M_GLOW);
            sc.Cone({ h.x, h.y, h.z + 0.055f }, 0.065f, 0.01f, 0.05f, M_DARK);
            sc.Light(h, V3{ 1.f, 0.60f, 0.26f } * 0.16f, 1.4f, 1);
        }
        sc.Build();
    }

    constexpr V3 kSolidAt = { 3.35f, 2.05f, kRingZ + 1.45f }; // avlunun üstünde süzülen altın cisim

    inline void BuildSolid(Scene& sc, float turn)
    {
        Builder b{ sc };
        b.ThreeCubes({ 0.f, 0.f, 0.f }, 0.33f, turn);
        sc.Light({ 0.f, 0.f, -1.1f }, V3{ 1.f, 0.62f, 0.28f } * 1.1f, 3.f, W_MAIN);
        sc.Build();
    }

    // Uzaktaki anıtlar: 0 → dev Penrose üçgeni, 1 → kemerli geçit ve kuleler
    inline void BuildFar(Scene& sc, int kind)
    {
        Builder b{ sc };
        if (kind == 0)
        {
            const float L = 7.f, w = 0.62f, h = 2.f * w;
            const V3 o = { 0.f, 0.f, 1.2f };
            // düşey kol, taban kolu, uzak kol; tepe parçası yakındaki kulenin üstüne oturur
            b.world = W_NEAR;
            b.Box(o.x - w, o.y - w, o.z - h, o.x + w, o.y + w, o.z + L - h);
            b.Box(o.x - L - w, o.y - w, o.z - h, o.x - w, o.y + w, o.z);
            const float cut = 3.4f * w;
            Prim& t = b.Box(o.x - w, o.y - w, o.z + L - h, o.x + w, o.y + cut, o.z + L);
            t.hide = F_PY;
            b.world = W_FAR;
            b.Box(o.x - L - w, o.y - L + cut, o.z - h, o.x - L + w, o.y - w, o.z);
            b.world = W_NEAR | W_FAR;
            b.Box(o.x - 1.4f, o.y - 1.4f, 0.f, o.x + 1.4f, o.y + 1.4f, 0.35f, M_TRIM);
            b.Box(o.x - L - 1.4f, o.y - 1.4f, 0.f, o.x - L + 1.4f, o.y + 1.4f, 0.35f, M_TRIM);
        }
        else
        {
            b.world = W_MAIN;
            for (int i = 0; i < 2; i++)
            {
                float v = i ? -7.2f : 0.f, h = i ? 8.2f : 6.0f;
                b.Box(-1.f, v - 1.f, 0.f, 1.f, v + 1.f, h);
                sc.AddCut(0, 0.8f, 2.f, v, 0.32f, h - 2.1f, h - 1.1f, 1.3f, 1.f);
                sc.AddCut(1, v + 0.8f, v + 2.f, 0.f, 0.32f, h - 2.1f, h - 1.1f, 1.3f, 1.f);
                b.Box(-1.2f, v - 1.2f, h, 1.2f, v + 1.2f, h + 0.25f, M_TRIM);
                b.Dome({ 0.f, v, h + 0.25f }, 0.95f, 1.9f);
                b.Finial({ 0.f, v, h + 2.1f }, 1.4f);
                b.Box(-1.4f, v - 1.4f, 0.f, 1.4f, v + 1.4f, 0.35f, M_TRIM);
            }
            b.Box(-0.6f, -6.4f, 0.f, 0.6f, -0.8f, 4.1f);
            for (int i = 0; i < 3; i++) sc.AddCut(0, -2.f, 2.f, -1.85f - 1.75f * static_cast<float>(i), 0.62f, -1.f, 2.2f, 1.3f);
            b.Box(-0.75f, -6.4f, 4.1f, 0.75f, -0.8f, 4.35f, M_TRIM);
        }
        sc.Build();
    }

    inline void BuildCitadel(Scene& sc)
    {
        Builder b{ sc };
        b.Quay();
        b.Ring();
        b.Facades();
        b.Court();
        b.Aqueduct();
        b.Garden();
        sc.Build();
    }
}
