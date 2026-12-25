#pragma once

// İmkânsız Mimari — çevrimdışı ışın izleyici.
// Yalnızca sahne açılırken arka planda bir kez çalışır; çıktısı birkaç bitmap'tir, her karede ışın izlenmez.
// Windows/Direct2D bağımlılığı yoktur; aynı kod Linux'ta da birebir aynı görüntüyü üretir.
//
// Kamera gerçek izometriktir (bakış yönü -(1,1,1)). Bu yüzden (u,v,z) ile (u+k,v+k,z+k) ekranda aynı
// noktaya düşer: sahnedeki bütün "imkânsız" bağlantılar (kapanan merdiven, yukarı akan su) bu eşitlikle kurulur.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Escher
{
    struct V3
    {
        float x = 0.f, y = 0.f, z = 0.f;
    };
    inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
    inline V3 operator*(V3 a, V3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
    inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline V3 Cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    inline V3 Norm(V3 a) { float l = sqrtf(Dot(a, a)); return l > 1e-12f ? a * (1.f / l) : a; }
    inline V3 Mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
    inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
    inline float Sat(float v) { return Clamp(v, 0.f, 1.f); }
    inline float Smooth(float a, float b, float x) { float t = Sat((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
    inline float& At(V3& v, int a) { return a == 0 ? v.x : (a == 1 ? v.y : v.z); }
    inline float At(const V3& v, int a) { return a == 0 ? v.x : (a == 1 ? v.y : v.z); }

    inline uint32_t Hash(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
        return x;
    }
    inline float Hash01(int a, int b, int c)
    {
        return (Hash(static_cast<uint32_t>(a) * 73856093u ^ static_cast<uint32_t>(b) * 19349663u ^ static_cast<uint32_t>(c) * 83492791u) & 0xFFFFFFu) / 16777216.f;
    }

    constexpr float kIsoC = 0.86602540378f;
    constexpr float kInf = 1e30f;

    // Dünya → ekran (birim cinsinden; piksel için S ile çarpılır)
    inline void Project(V3 p, float& x, float& y)
    {
        x = (p.x - p.y) * kIsoC;
        y = (p.x + p.y) * 0.5f - p.z;
    }

    enum Mat : uint8_t { M_STONE, M_TRIM, M_ROOF, M_GOLD, M_WATER, M_GLOW, M_DARK, M_CLOAK, M_SKIN, M_LEAF, M_COUNT };
    enum Shape : uint8_t { S_BOX, S_CONE, S_BALL, S_POLY };
    enum Face : uint8_t { F_PX = 1, F_PY = 2, F_PZ = 4 }; // kameraya bakan üç yüz

    // Kemer/pencere boşluğu: bir eksen boyunca uzanan, üstü yuvarlak ya da sivri dışbükey kesici
    struct Cut
    {
        int axis = 0;                // 0: u boyunca, 1: v boyunca
        float a0 = 0.f, a1 = 0.f;    // eksen boyunca aralık
        float c = 0.f, h = 0.f;      // yanal merkez ve yarı genişlik
        float zb = 0.f, zs = 0.f;    // taban ve kemer başlangıcı
        float R = 0.f;               // yay yarıçapı (R == h: yarım daire, R > h: sivri kemer)
        float glow = 0.f;            // arka duvarın sıcak ışığı
    };

    struct Prim
    {
        Shape shape = S_BOX;
        Mat mat = M_STONE;
        uint8_t hide = 0;       // birincil ışında görünmez sayılan yüzler (imkânsız ek yerleri)
        uint8_t world = 1;      // gölge/ışık hangi dünya parçasıyla etkileşir (bit maskesi)
        uint8_t front = 0;      // 1: yürüyen figürlerin önünde kalır
        uint8_t plain = 0;      // 1: taş örgüsü çizilmez
        uint8_t seam = 0;       // 1: yan kenarlar bitişik parçayla sürer, pah çizilmez
        float bias = 0.f;       // yalnızca görünürlükte kullanılan derinlik kaydırması
        V3 lo, hi;              // kutu sınırları / sınırlayıcı kutu
        int cut0 = 0, cutN = 0; // Scene::cuts aralığı
        int8_t gate = -1;       // Scene::gates
        uint8_t open = 0;       // koni dilimi: 1 alt kapak yok, 2 üst kapak yok
        // koni/küre
        V3 c;
        float r0 = 0.f, r1 = 0.f, s0 = 0.f, s1 = 0.f; // yarıçaplar ve yumuşak normal eğimleri
        // çokyüzlü (merkez c çevresinde düzlemler)
        int pl0 = 0, plN = 0;
    };

    // İmkânsız ek yeri: birincil ışın bu dikdörtgenden geçerse bağlı parçaların hiçbirini görmez,
    // arkadaki (gerçekte uzaktaki) devamını görür
    struct Gate
    {
        int axis = 1;
        float at = 0.f;
        V3 lo, hi;          // hi.z: korkuluk üstü
        float curb = 0.f;   // korkuluk kalınlığı
        float water = 0.f;  // korkuluklar arasında üst sınır su yüzeyidir
    };

    struct Lamp
    {
        V3 p;
        V3 col;
        float reach = 3.f;
        uint8_t world = 1;
    };

    struct Hit
    {
        float t = kInf;
        int prim = -1;
        V3 n;
        float glow = 0.f;  // kesici arka duvarı ışığı
        float gz = 0.f;    // ışıklı duvarda yükseklik (0 taban, 1 tepe)
        uint8_t inCut = 0;
    };

    struct Node
    {
        V3 lo, hi;
        int left = -1, right = -1;
        int first = 0, count = 0;
    };

    struct Plane { V3 n; float d; };

    struct Scene
    {
        std::vector<Prim> prims;
        std::vector<Cut> cuts;
        std::vector<Plane> planes;
        std::vector<Lamp> lamps;
        std::vector<Gate> gates;
        std::vector<Node> nodes;
        std::vector<int> order;

        // ── kurulum yardımcıları ──
        Prim& Box(float u0, float v0, float z0, float u1, float v1, float z1, Mat m = M_STONE)
        {
            Prim p;
            p.mat = m;
            p.lo = { u0, v0, z0 };
            p.hi = { u1, v1, z1 };
            p.cut0 = static_cast<int>(cuts.size());
            prims.push_back(p);
            return prims.back();
        }

        // Son eklenen kutuya kemer açar
        void AddCut(int axis, float a0, float a1, float c, float h, float zb, float zs, float sharp, float glow = 0.f)
        {
            Cut k;
            k.axis = axis; k.a0 = a0; k.a1 = a1; k.c = c; k.h = h; k.zb = zb; k.zs = zs;
            k.R = h * sharp; k.glow = glow;
            cuts.push_back(k);
            prims.back().cutN++;
        }

        Prim& Cone(V3 c, float r0, float r1, float height, Mat m, float s0 = -99.f, float s1 = -99.f)
        {
            Prim p;
            p.shape = S_CONE;
            p.mat = m;
            p.plain = 1;
            p.c = c;
            p.r0 = r0; p.r1 = r1;
            float slope = (r0 - r1) / height;
            p.s0 = s0 > -90.f ? s0 : slope;
            p.s1 = s1 > -90.f ? s1 : slope;
            float r = r0 > r1 ? r0 : r1;
            p.lo = { c.x - r, c.y - r, c.z };
            p.hi = { c.x + r, c.y + r, c.z + height };
            prims.push_back(p);
            return prims.back();
        }

        Prim& Ball(V3 c, float r, Mat m)
        {
            Prim p;
            p.shape = S_BALL;
            p.mat = m;
            p.plain = 1;
            p.c = c;
            p.r0 = r;
            p.lo = { c.x - r, c.y - r, c.z - r };
            p.hi = { c.x + r, c.y + r, c.z + r };
            prims.push_back(p);
            return prims.back();
        }

        // Profil eğrisini (yarıçap, yükseklik) yumuşak normalli koni dilimlerine böler: kubbe, sütun, külah
        void Lathe(V3 c, const float (*prof)[2], int n, float rs, float zs, Mat m, uint8_t world, uint8_t front, float bias = 0.f)
        {
            for (int i = 0; i + 1 < n; i++)
            {
                float h = (prof[i + 1][1] - prof[i][1]) * zs;
                if (h < 1e-4f) continue;
                auto slope = [&](int k) {
                    int a = k > 0 ? k - 1 : 0, b = k + 1 < n ? k + 1 : n - 1;
                    float dz = (prof[b][1] - prof[a][1]) * zs;
                    return dz > 1e-4f ? (prof[a][0] - prof[b][0]) * rs / dz : 3.f;
                };
                Prim& p = Cone({ c.x, c.y, c.z + prof[i][1] * zs }, prof[i][0] * rs, prof[i + 1][0] * rs, h, m, slope(i), slope(i + 1));
                p.world = world;
                p.front = front;
                p.bias = bias;
                p.open = static_cast<uint8_t>((i > 0 ? 1 : 0) | (i + 2 < n ? 2 : 0));
            }
        }

        Prim& Poly(V3 c, float bound, const Plane* pl, int n, Mat m)
        {
            Prim p;
            p.shape = S_POLY;
            p.mat = m;
            p.plain = 1;
            p.c = c;
            p.pl0 = static_cast<int>(planes.size());
            p.plN = n;
            for (int i = 0; i < n; i++) planes.push_back(pl[i]);
            p.lo = { c.x - bound, c.y - bound, c.z - bound };
            p.hi = { c.x + bound, c.y + bound, c.z + bound };
            prims.push_back(p);
            return prims.back();
        }

        void Light(V3 p, V3 col, float reach, uint8_t world = 1) { lamps.push_back({ p, col, reach, world }); }

        // ── hızlandırma ağacı ──
        void Build()
        {
            order.resize(prims.size());
            for (size_t i = 0; i < prims.size(); i++) order[i] = static_cast<int>(i);
            nodes.clear();
            nodes.reserve(prims.size() * 2 + 2);
            if (!prims.empty()) Split(0, static_cast<int>(prims.size()));
        }

        int Split(int first, int count)
        {
            int id = static_cast<int>(nodes.size());
            nodes.push_back({});
            Node nd;
            nd.lo = { kInf, kInf, kInf };
            nd.hi = { -kInf, -kInf, -kInf };
            V3 clo = nd.lo, chi = nd.hi;
            for (int i = first; i < first + count; i++)
            {
                const Prim& p = prims[static_cast<size_t>(order[static_cast<size_t>(i)])];
                for (int a = 0; a < 3; a++)
                {
                    At(nd.lo, a) = fminf(At(nd.lo, a), At(p.lo, a));
                    At(nd.hi, a) = fmaxf(At(nd.hi, a), At(p.hi, a));
                    float m = (At(p.lo, a) + At(p.hi, a)) * 0.5f;
                    At(clo, a) = fminf(At(clo, a), m);
                    At(chi, a) = fmaxf(At(chi, a), m);
                }
            }
            nd.first = first;
            nd.count = count;
            if (count > 3)
            {
                V3 e = chi - clo;
                int ax = e.x > e.y ? (e.x > e.z ? 0 : 2) : (e.y > e.z ? 1 : 2);
                float mid = (At(clo, ax) + At(chi, ax)) * 0.5f;
                int i = first, j = first + count - 1;
                while (i <= j)
                {
                    const Prim& p = prims[static_cast<size_t>(order[static_cast<size_t>(i)])];
                    if ((At(p.lo, ax) + At(p.hi, ax)) * 0.5f < mid) i++;
                    else { int t = order[static_cast<size_t>(i)]; order[static_cast<size_t>(i)] = order[static_cast<size_t>(j)]; order[static_cast<size_t>(j)] = t; j--; }
                }
                int nl = i - first;
                if (nl > 0 && nl < count)
                {
                    nd.count = 0;
                    nd.left = Split(first, nl);
                    nd.right = Split(first + nl, count - nl);
                }
            }
            nodes[static_cast<size_t>(id)] = nd;
            return id;
        }

        // ── kesişimler ──
        static bool Slab(const V3& lo, const V3& hi, const V3& o, const V3& inv, float tmax)
        {
            float t0 = (lo.x - o.x) * inv.x, t1 = (hi.x - o.x) * inv.x;
            float a = fminf(t0, t1), b = fmaxf(t0, t1);
            t0 = (lo.y - o.y) * inv.y; t1 = (hi.y - o.y) * inv.y;
            a = fmaxf(a, fminf(t0, t1)); b = fminf(b, fmaxf(t0, t1));
            t0 = (lo.z - o.z) * inv.z; t1 = (hi.z - o.z) * inv.z;
            a = fmaxf(a, fminf(t0, t1)); b = fminf(b, fmaxf(t0, t1));
            return b >= fmaxf(a, 0.f) && a < tmax;
        }

        // Kemer kesitinin (yanal x, yükseklik z) ışınla kesişim aralığı
        static bool CutSpan(const Cut& k, const V3& o, const V3& d, float& t0, float& t1)
        {
            float oa = At(o, k.axis), da = At(d, k.axis);
            int la = 1 - k.axis;
            float ol = At(o, la) - k.c, dl = At(d, la);
            float a0 = -kInf, a1 = kInf;
            auto slab = [](float o1, float d1, float lo, float hi, float& s0, float& s1) {
                if (fabsf(d1) < 1e-9f) { if (o1 < lo || o1 > hi) s1 = -kInf; return; }
                float x = (lo - o1) / d1, y = (hi - o1) / d1;
                if (x > y) { float t = x; x = y; y = t; }
                if (x > s0) s0 = x;
                if (y < s1) s1 = y;
            };
            slab(oa, da, k.a0, k.a1, a0, a1);
            slab(ol, dl, -k.h, k.h, a0, a1);
            if (a1 <= a0) return false;

            float r0 = a0, r1 = a1; // dikdörtgen bölüm
            slab(o.z, d.z, k.zb, k.zs, r0, r1);

            float c0 = a0, c1 = a1; // yay bölümü
            slab(o.z, d.z, k.zs, k.zs + k.R + 1.f, c0, c1);
            for (int s = -1; s <= 1 && c1 > c0; s += 2)
            {
                float cx = ol - static_cast<float>(s) * (k.R - k.h), cz = o.z - k.zs;
                float sh = 0.5f * (c0 + c1); // yakın noktadan çöz (hassasiyet)
                cx += dl * sh;
                cz += d.z * sh;
                float A = dl * dl + d.z * d.z, B = cx * dl + cz * d.z, C = cx * cx + cz * cz - k.R * k.R;
                if (A < 1e-9f) { if (C > 0.f) c1 = -kInf; continue; }
                float D = B * B - A * C;
                if (D <= 0.f) { c1 = -kInf; break; }
                D = sqrtf(D);
                float x = (-B - D) / A + sh, y = (-B + D) / A + sh;
                if (x > c0) c0 = x;
                if (y < c1) c1 = y;
            }
            bool r = r1 > r0, c = c1 > c0;
            if (!r && !c) return false;
            t0 = r ? (c ? fminf(r0, c0) : r0) : c0;
            t1 = r ? (c ? fmaxf(r1, c1) : r1) : c1;
            return t1 > t0;
        }

        static V3 CutNormal(const Cut& k, const V3& p, bool& backWall)
        {
            float a = At(p, k.axis), l = At(p, 1 - k.axis) - k.c;
            V3 n;
            backWall = false;
            float best = fabsf(a - k.a0);
            At(n, k.axis) = 1.f;
            backWall = true;
            float e = fabsf(a - k.a1);
            if (e < best) { best = e; n = {}; At(n, k.axis) = -1.f; }
            e = fabsf(p.z - k.zb);
            if (e < best) { best = e; n = { 0.f, 0.f, 1.f }; backWall = false; }
            if (p.z <= k.zs)
            {
                e = k.h - fabsf(l);
                if (fabsf(e) < best) { n = {}; At(n, 1 - k.axis) = l > 0.f ? -1.f : 1.f; backWall = false; }
            }
            else
            {
                float s = l > 0.f ? -1.f : 1.f;
                float cx = l - s * (k.R - k.h), cz = p.z - k.zs;
                float r = sqrtf(cx * cx + cz * cz);
                if (fabsf(r - k.R) < best) { n = {}; At(n, 1 - k.axis) = -cx / r; n.z = -cz / r; backWall = false; }
            }
            return n;
        }

        bool HitBox(const Prim& p, const V3& o, const V3& d, float tmin, float tmax, bool primary, Hit& h) const
        {
            float t0 = -kInf, t1 = kInf;
            int ax = 0;
            float sgn = 1.f;
            for (int a = 0; a < 3; a++)
            {
                float oa = At(o, a), da = At(d, a);
                if (fabsf(da) < 1e-9f)
                {
                    if (oa < At(p.lo, a) || oa > At(p.hi, a)) return false;
                    continue;
                }
                float x = (At(p.lo, a) - oa) / da, y = (At(p.hi, a) - oa) / da;
                float s = -1.f;
                if (x > y) { float t = x; x = y; y = t; s = 1.f; }
                if (x > t0) { t0 = x; ax = a; sgn = s; }
                if (y < t1) t1 = y;
            }
            if (t1 <= t0 || t1 < tmin) return false;
            if (primary && p.hide && sgn > 0.f && (p.hide & (1 << ax))) return false;

            float t = t0;
            V3 n;
            At(n, ax) = sgn;
            bool entered = t0 >= tmin;
            uint8_t inCut = 0;
            float glow = 0.f, gz = 0.f;
            if (p.cutN)
            {
                if (!entered) t = tmin;
                for (int guard = 0; guard <= p.cutN; guard++)
                {
                    bool moved = false;
                    for (int i = 0; i < p.cutN; i++)
                    {
                        const Cut& k = cuts[static_cast<size_t>(p.cut0 + i)];
                        float a, b;
                        if (!CutSpan(k, o, d, a, b) || a > t + 1e-4f || b <= t + 1e-4f) continue;
                        t = b;
                        if (t >= t1 - 1e-5f) return false;
                        bool back = false;
                        n = CutNormal(k, o + d * t, back);
                        inCut = 1;
                        entered = true;
                        glow = k.glow * (back ? 1.f : 0.34f);
                        gz = Sat((o.z + d.z * t - k.zb) / (k.zs + k.h - k.zb));
                        moved = true;
                    }
                    if (!moved) break;
                }
            }
            if (!entered || t < tmin || t >= tmax) return false;
            h.t = t;
            h.n = n;
            h.glow = glow;
            h.gz = gz;
            h.inCut = inCut;
            return true;
        }

        static bool HitCone(const Prim& p, const V3& o, const V3& d, float tmin, float tmax, Hit& h)
        {
            float H = p.hi.z - p.lo.z;
            float k = (p.r1 - p.r0) / H;
            // kamera çok uzakta: hassasiyet için başlangıç nesnenin yanına taşınır
            const float tc = Dot(p.c - o, d);
            V3 q = o + d * tc - p.c;
            tmin -= tc;
            tmax -= tc;
            float ra = p.r0 + k * q.z, rd = k * d.z;
            float A = d.x * d.x + d.y * d.y - rd * rd;
            float B = q.x * d.x + q.y * d.y - ra * rd;
            float C = q.x * q.x + q.y * q.y - ra * ra;
            float best = tmax;
            bool ok = false;
            float D = B * B - A * C;
            if (fabsf(A) > 1e-9f && D >= 0.f)
            {
                D = sqrtf(D);
                for (int s = -1; s <= 1; s += 2)
                {
                    float t = (-B + static_cast<float>(s) * D) / A;
                    float z = q.z + d.z * t;
                    if (t < tmin || t >= best || z < -2e-3f || z > H + 2e-3f || p.r0 + k * z < 0.f) continue;
                    best = t;
                    ok = true;
                    float px = q.x + d.x * t, py = q.y + d.y * t;
                    float sl = p.s0 + (p.s1 - p.s0) * Sat(z / H);
                    float r = sqrtf(px * px + py * py) + 1e-6f;
                    h.n = Norm({ px / r, py / r, sl });
                }
            }
            if (fabsf(d.z) > 1e-9f)
                for (int s = 0; s < 2; s++)
                {
                    if (p.open & (1 << s)) continue;
                    float zc = s ? H : 0.f, r = s ? p.r1 : p.r0;
                    float t = (zc - q.z) / d.z;
                    if (t < tmin || t >= best) continue;
                    float px = q.x + d.x * t, py = q.y + d.y * t;
                    if (px * px + py * py > r * r) continue;
                    best = t;
                    ok = true;
                    h.n = { 0.f, 0.f, s ? 1.f : -1.f };
                }
            if (ok) { h.t = best + tc; h.glow = 0.f; h.inCut = 0; }
            return ok;
        }

        bool HitPrim(const Prim& p, const V3& o, const V3& d, float tmin, float tmax, bool primary, Hit& h) const
        {
            if (primary && p.gate >= 0)
            {
                const Gate& g = gates[static_cast<size_t>(p.gate)];
                V3 q = o + d * ((g.at - At(o, g.axis)) / At(d, g.axis));
                bool in = true;
                for (int a = 0; a < 3; a++)
                    if (a != g.axis && (At(q, a) < At(g.lo, a) || At(q, a) > At(g.hi, a))) in = false;
                float side = At(q, 1 - g.axis);
                if (q.z > g.water && side > At(g.lo, 1 - g.axis) + g.curb && side < At(g.hi, 1 - g.axis) - g.curb - (g.hi.z - q.z)) in = false;
                if (in) return false;
            }
            if (p.shape == S_BOX) return HitBox(p, o, d, tmin, tmax, primary, h);
            if (p.shape == S_CONE) return HitCone(p, o, d, tmin, tmax, h);
            if (p.shape == S_BALL)
            {
                const float tc = Dot(p.c - o, d);
                V3 q = o + d * tc - p.c;
                float D = p.r0 * p.r0 - Dot(q, q);
                if (D < 0.f) return false;
                D = sqrtf(D);
                float t = tc - D;
                if (t < tmin) t = tc + D;
                if (t < tmin || t >= tmax) return false;
                h.t = t; h.glow = 0.f; h.inCut = 0;
                h.n = Norm(q + d * (t - tc));
                return true;
            }
            V3 q = o - p.c;
            float t0 = -kInf, t1 = kInf;
            V3 n;
            for (int i = 0; i < p.plN; i++)
            {
                const Plane& pl = planes[static_cast<size_t>(p.pl0 + i)];
                float dn = Dot(pl.n, d), on = pl.d - Dot(pl.n, q);
                if (fabsf(dn) < 1e-9f) { if (on < 0.f) return false; continue; }
                float t = on / dn;
                if (dn < 0.f) { if (t > t0) { t0 = t; n = pl.n; } }
                else if (t < t1) t1 = t;
            }
            if (t1 <= t0 || t0 < tmin || t0 >= tmax) return false;
            h.t = t0; h.n = n; h.glow = 0.f; h.inCut = 0;
            return true;
        }

        // En yakın kesişim. world=0: hepsi (birincil ışın), değilse yalnızca o dünyanın parçaları.
        bool Closest(const V3& o, const V3& d, float tmin, float tmax, uint8_t world, Hit& out) const
        {
            if (nodes.empty()) return false;
            const bool primary = world == 0;
            V3 inv = { 1.f / (fabsf(d.x) < 1e-9f ? 1e-9f : d.x), 1.f / (fabsf(d.y) < 1e-9f ? 1e-9f : d.y), 1.f / (fabsf(d.z) < 1e-9f ? 1e-9f : d.z) };
            int st[64], sp = 0;
            st[sp++] = 0;
            float best = tmax;
            bool ok = false;
            while (sp)
            {
                const Node& nd = nodes[static_cast<size_t>(st[--sp])];
                // bias yüzünden birincil ışında mesafeyle budama yapılmaz
                if (!Slab(nd.lo, nd.hi, o, inv, primary ? kInf : best)) continue;
                if (nd.left >= 0) { st[sp++] = nd.left; st[sp++] = nd.right; continue; }
                for (int i = nd.first; i < nd.first + nd.count; i++)
                {
                    int id = order[static_cast<size_t>(i)];
                    const Prim& p = prims[static_cast<size_t>(id)];
                    if (world && !(p.world & world)) continue;
                    if (!Slab(p.lo, p.hi, o, inv, primary ? kInf : best)) continue;
                    Hit h;
                    float lim = primary ? best + p.bias : best;
                    if (!HitPrim(p, o, d, tmin, lim, primary, h)) continue;
                    best = primary ? h.t - p.bias : h.t;
                    out = h;
                    out.prim = id;
                    ok = true;
                }
            }
            return ok;
        }

        bool Blocked(const V3& o, const V3& d, float tmax, uint8_t world) const
        {
            V3 inv = { 1.f / (fabsf(d.x) < 1e-9f ? 1e-9f : d.x), 1.f / (fabsf(d.y) < 1e-9f ? 1e-9f : d.y), 1.f / (fabsf(d.z) < 1e-9f ? 1e-9f : d.z) };
            int st[64], sp = 0;
            if (nodes.empty()) return false;
            st[sp++] = 0;
            while (sp)
            {
                const Node& nd = nodes[static_cast<size_t>(st[--sp])];
                if (!Slab(nd.lo, nd.hi, o, inv, tmax)) continue;
                if (nd.left >= 0) { st[sp++] = nd.left; st[sp++] = nd.right; continue; }
                for (int i = nd.first; i < nd.first + nd.count; i++)
                {
                    const Prim& p = prims[static_cast<size_t>(order[static_cast<size_t>(i)])];
                    if (!(p.world & world) || p.mat == M_GLOW) continue;
                    if (!Slab(p.lo, p.hi, o, inv, tmax)) continue;
                    Hit h;
                    if (HitPrim(p, o, d, 1e-3f, tmax, false, h)) return true;
                }
            }
            return false;
        }
    };

    // ── çok çekirdekli satır dağıtıcı (platform tarafı sağlar) ──
    struct Pool
    {
        virtual void Rows(int n, void (*fn)(void* ctx, int row), void* ctx) = 0;
        std::atomic<bool>* cancel = nullptr;
        bool Cancelled() const { return cancel && cancel->load(std::memory_order_relaxed); }

    protected:
        ~Pool() = default;
    };

    template <class F>
    inline void ForRows(Pool& pool, int n, F f)
    {
        pool.Rows(n, [](void* c, int y) { (*static_cast<F*>(c))(y); }, &f);
    }

    struct Look
    {
        V3 toLight = { -0.30f, 0.74f, 0.60f };
        V3 key, sky, horizon, ground;  // gece: alacakaranlık ışığı ve gök dolgusu
        V3 dKey, dSky, dGround;        // sudaki gündüz dünyası
        V3 lamp = { 1.f, 0.60f, 0.26f };
        V3 albedo[M_COUNT];
        int ao = 12;       // ortam ışını sayısı
        int shadow = 3;    // yumuşak gölge ışını sayısı
        float engrave = 0.f; // gravür tarama dokusu
    };

    // Doğrusal renk → ekran (yumuşak omuzlu ton eğrisi + sRGB)
    inline float Tone(float x)
    {
        x = x < 0.f ? 0.f : x;
        x = x * (1.f + x * 0.12f) / (1.f + x * 0.52f);
        return powf(Sat(x), 1.f / 2.2f);
    }
    inline V3 Tone(V3 c) { return { Tone(c.x), Tone(c.y), Tone(c.z) }; }
    inline V3 Lin(uint32_t hex)
    {
        auto f = [](uint32_t v) { return powf(static_cast<float>(v & 255) / 255.f, 2.2f); };
        return { f(hex >> 16), f(hex >> 8), f(hex) };
    }

    // Önceden çarpılmış BGRA bitmap
    struct Image
    {
        int w = 0, h = 0;
        int x = 0, y = 0; // kırpmadan sonra ana bitmap içindeki yeri
        std::vector<uint32_t> px;
        // Boş kenarları atar (ekran kartında gereksiz alan boyanmaz)
        void Crop()
        {
            int x0 = w, y0 = h, x1 = -1, y1 = -1;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++)
                    if (px[static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i)])
                    {
                        if (i < x0) x0 = i;
                        if (i > x1) x1 = i;
                        if (j < y0) y0 = j;
                        y1 = j;
                    }
            if (x1 < 0) { w = h = 0; Drop(); return; }
            x0 = x0 > 0 ? x0 - 1 : 0; y0 = y0 > 0 ? y0 - 1 : 0;
            x1 = x1 < w - 1 ? x1 + 1 : x1; y1 = y1 < h - 1 ? y1 + 1 : y1;
            int nw = x1 - x0 + 1, nh = y1 - y0 + 1;
            std::vector<uint32_t> q(static_cast<size_t>(nw) * static_cast<size_t>(nh));
            for (int j = 0; j < nh; j++)
                for (int i = 0; i < nw; i++)
                    q[static_cast<size_t>(j) * static_cast<size_t>(nw) + static_cast<size_t>(i)] = px[static_cast<size_t>(j + y0) * static_cast<size_t>(w) + static_cast<size_t>(i + x0)];
            px.swap(q);
            x += x0; y += y0; w = nw; h = nh;
        }
        void Size(int W, int H) { x = y = 0; w = W; h = H; px.assign(static_cast<size_t>(W) * static_cast<size_t>(H), 0u); }
        void Drop() { std::vector<uint32_t>().swap(px); }
        void Put(int px_, int py_, V3 c, float a, float dither = 0.f)
        {
            auto q = [dither](float v) { return static_cast<uint32_t>(Clamp(v * 255.f + 0.5f + dither, 0.f, 255.f)); };
            uint32_t A = static_cast<uint32_t>(Clamp(a * 255.f + 0.5f, 0.f, 255.f));
            uint32_t r = q(c.x), g = q(c.y), b = q(c.z);
            px[static_cast<size_t>(py_) * static_cast<size_t>(w) + static_cast<size_t>(px_)] = (A << 24) | (r << 16) | (g << 8) | b;
        }
    };

    struct Layers
    {
        Image base;   // gece görünümü (önceden çarpılmış)
        Image light;  // yalnızca eklenen lamba ışığı (alfa = 0 → toplamalı)
        Image front;  // figürlerin önünde kalan parçalar (gece + orta düzey ışık)
        Image day;    // sudaki yansıma: aynı yapı, gündüz ışığında, sütun sütun ters çevrilmiş
    };

    struct Pixel
    {
        V3 amb, lamp;      // ışık (yansıtma payı hariç)
        V3 n;
        float depth = kInf;
        float key = 0.f;
        int prim = -1;
        uint8_t cut = 0;
    };

    struct Tracer
    {
        const Scene& sc;
        const Look& lk;
        float S, ox, oy; // birim başına piksel ve dünya (0,0,0)'ın bitmap içindeki yeri

        static constexpr float kFar = 120.f;

        void Ray(float px, float py, V3& o, V3& d) const
        {
            float x = (px - ox) / S, y = (py - oy) / S;
            float h = x / (2.f * kIsoC);
            o = { y + h + kFar, y - h + kFar, kFar };
            d = { -0.57735026919f, -0.57735026919f, -0.57735026919f };
        }

        // Yüzey rengi: taş örgüsü, derz, kenar pahı ve bloktan bloğa ton farkı
        V3 Albedo(const Prim& p, const Hit& h, const V3& q, float& edge) const
        {
            V3 a = lk.albedo[p.mat];
            edge = 0.f;
            if (p.shape != S_BOX) return a;
            const float foot = 1.0f / S;
            int ax = fabsf(h.n.x) > 0.5f ? 0 : (fabsf(h.n.y) > 0.5f ? 1 : 2);
            if (!h.inCut)
            {
                float e = kInf;
                for (int k = 0; k < 3; k++)
                    if (k != ax)
                    {
                        float hiE = At(p.hi, k) - At(q, k), loE = At(q, k) - At(p.lo, k);
                        if (p.seam && k != 2) continue;
                        if (!(p.hide & (1 << k))) e = fminf(e, hiE);
                        if (ax == 2 && !(p.hide & (16 << k))) e = fminf(e, loE);
                    }
                float bw = fmaxf(0.030f, foot * 1.1f);
                edge = 1.f - Smooth(bw * 0.45f, bw * 1.35f, e);
            }
            if (p.plain || h.inCut || (p.mat != M_STONE && p.mat != M_TRIM)) return a;

            // Yüzey koordinatları. Izgara (k,k,k) ötelemesinde kaymasın diye ekrana göre sabitlenir.
            float s, t, bs, bt;
            if (ax == 2) { s = q.x - q.z; t = q.y - q.z; bs = 0.5f; bt = 0.5f; }
            else { t = ax == 0 ? q.z - q.x + p.hi.x : q.z - q.y + p.hi.y; t = q.z; s = ax == 0 ? q.y - q.x : q.x - q.y; bs = 0.52f; bt = 0.24f; }
            float row = floorf(t / bt);
            float so = s / bs + (ax == 2 ? 0.f : 0.5f * (row - 2.f * floorf(row * 0.5f)));
            float col = floorf(so);
            float fs = (so - col) * bs, ft = t - row * bt;
            float ds = fminf(fs, bs - fs), dt = fminf(ft, bt - ft);
            float w = 0.008f;
            auto line = [&](float dist) {
                float vis = Sat(w * 2.2f / foot);
                return (1.f - Smooth(w * 0.5f, w * 0.5f + fmaxf(w, foot), dist)) * vis;
            };
            float j = fmaxf(line(ds), line(dt));
            float tone = Hash01(static_cast<int>(row), static_cast<int>(col), ax + 11) - 0.5f;
            float warm = Hash01(static_cast<int>(col), static_cast<int>(row), ax + 31) - 0.5f;
            float k = 1.f + tone * 0.13f;
            a = a * V3{ k * (1.f + warm * 0.05f), k, k * (1.f - warm * 0.05f) };
            return a * (1.f - 0.20f * j);
        }

        // Yarıküre örneklemesi: düşük sapmalı R2 dizisi
        static void Sample(int i, float r1, float r2, float& a, float& b)
        {
            a = r1 + 0.7548776662f * static_cast<float>(i); a -= floorf(a);
            b = r2 + 0.5698402910f * static_cast<float>(i); b -= floorf(b);
        }

        void Shade(const V3& q, const V3& n, const Prim& p, uint32_t seed, Pixel& out) const
        {
            const uint8_t w = p.world;
            V3 o = q + n * (p.shape == S_BOX ? 0.004f : 0.02f);
            float r1 = (Hash(seed) & 0xFFFFFF) / 16777216.f, r2 = (Hash(seed ^ 0x9E3779B9u) & 0xFFFFFF) / 16777216.f;

            // yönlü ışık
            V3 L = Norm(lk.toLight);
            float ndl = Dot(n, L);
            out.key = 0.f;
            if (ndl > 0.f)
            {
                V3 t1 = Norm(Cross(L, { 0.f, 0.f, 1.f })), t2 = Cross(L, t1);
                float vis = 0.f;
                for (int i = 0; i < lk.shadow; i++)
                {
                    float a, b;
                    Sample(i, r1, r2, a, b);
                    float rr = sqrtf(a) * 0.055f, th = b * 6.2831853f;
                    V3 d = Norm(L + t1 * (rr * cosf(th)) + t2 * (rr * sinf(th)));
                    if (!sc.Blocked(o, d, 60.f, w)) vis += 1.f;
                }
                out.key = ndl * vis / static_cast<float>(lk.shadow);
            }

            // gök dolgusu + tek sekme
            V3 tx = fabsf(n.z) > 0.9f ? V3{ 1.f, 0.f, 0.f } : Norm(Cross({ 0.f, 0.f, 1.f }, n));
            V3 ty = Cross(n, tx);
            V3 amb, lamp;
            for (int i = 0; i < lk.ao; i++)
            {
                float a, b;
                Sample(i, r2, r1, a, b);
                float rr = sqrtf(a), th = b * 6.2831853f, zz = sqrtf(fmaxf(0.f, 1.f - a));
                V3 d = tx * (rr * cosf(th)) + ty * (rr * sinf(th)) + n * zz;
                Hit h;
                if (sc.Closest(o, d, 1e-3f, 9.f, w, h))
                {
                    const Prim& hp = sc.prims[static_cast<size_t>(h.prim)];
                    V3 al = lk.albedo[hp.mat];
                    float reach = Sat(h.t / 9.f);
                    // yakın yüzeyden sekme; uzaktaki engel göğü yarı kapatır
                    amb = amb + al * lk.sky * (0.30f + 0.35f * reach);
                    if (Dot(h.n, L) > 0.f) amb = amb + al * lk.key * (0.10f * Dot(h.n, L));
                    float g = hp.mat == M_GLOW ? 2.2f : h.glow;
                    if (g > 0.f) lamp = lamp + lk.lamp * g;
                }
                else
                {
                    float up = d.z;
                    float toHor = 1.f - fabsf(up);
                    V3 s = up > 0.f ? lk.sky : lk.ground;
                    amb = amb + s + lk.horizon * (toHor * toHor * toHor * (0.35f + 0.65f * Sat(Dot(d, { -0.6f, 0.6f, 0.f }) + 0.3f)));
                }
            }
            float k = 1.f / static_cast<float>(lk.ao);
            out.amb = amb * k;
            lamp = lamp * k;

            for (const Lamp& l : sc.lamps)
            {
                if (!(l.world & w)) continue;
                V3 d = l.p - o;
                float d2 = Dot(d, d);
                if (d2 > l.reach * l.reach) continue;
                float dist = sqrtf(d2);
                d = d * (1.f / dist);
                float nl = Dot(n, d);
                if (nl <= 0.f) continue;
                float f = 1.f - d2 / (l.reach * l.reach);
                f = f * f / (d2 + 0.10f);
                if (f * nl < 0.004f || sc.Blocked(o, d, dist - 0.05f, w)) continue;
                lamp = lamp + l.col * (f * nl);
            }
            out.lamp = lamp;
        }

        struct Out { V3 night, lamp, day, dayLamp; };

        Out Resolve(const Prim& p, const Hit& h, const V3& q, const Pixel& L) const
        {
            float edge;
            V3 a = Albedo(p, h, q, edge);
            Out r;
            V3 ambN = L.amb, key = lk.key * L.key;
            // pah: ışığa bakan ince kenar parıltısı
            float e = edge * (0.10f + 0.55f * L.key);
            r.night = a * (key + ambN) + (lk.key * 0.55f + lk.sky * 0.5f) * a * e;
            r.lamp = a * L.lamp * (1.f + edge * 0.35f);
            float av = (ambN.x + ambN.y + ambN.z) / (lk.sky.x + lk.sky.y + lk.sky.z + 1e-4f);
            r.day = a * (lk.dKey * L.key + lk.dSky * av) + lk.dKey * a * (e * 0.6f);
            r.dayLamp = {};
            if (h.glow > 0.f)
            {
                float g = h.glow * (0.18f + 1.05f * (1.f - h.gz) * (1.f - h.gz));
                r.lamp = r.lamp * 0.75f + lk.lamp * g;
                r.dayLamp = lk.lamp * (h.glow * 0.10f);
            }
            if (p.mat == M_GLOW)
            {
                r.lamp = r.lamp + lk.lamp * 1.5f + V3{ 0.12f, 0.08f, 0.03f };
                r.day = r.day + lk.lamp * 0.5f;
            }
            if (p.mat == M_GOLD)
            {
                // parlak metal: gök yansıması + keskin ışık
                V3 v = { 0.57735f, 0.57735f, 0.57735f };
                V3 rf = h.n * (2.f * Dot(h.n, v)) - v;
                float sp = powf(Sat(Dot(rf, Norm(lk.toLight))), 18.f);
                V3 env = Mix(lk.horizon * 1.2f, lk.sky * 1.4f, Smooth(-0.2f, 0.7f, rf.z));
                r.night = r.night * 0.55f + a * env * 1.3f + lk.key * a * (sp * 2.6f);
                r.day = r.day * 0.6f + a * (lk.dSky * 0.7f + lk.dKey * (sp * 2.f));
            }
            return r;
        }

        // Bitmap boyutu W×H; sonuç katmanlara yazılır.
        bool Render(Pool& pool, int W, int H, Layers& L, bool wantDay, bool wantFront) const
        {
            const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
            std::vector<Pixel> gb(N);
            std::vector<Hit> hits(N);

            // 1) birincil ışınlar + ışık
            ForRows(pool, H, [&](int y) {
                for (int x = 0; x < W; x++)
                {
                    size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                    V3 o, d;
                    Ray(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, o, d);
                    Hit h;
                    if (!sc.Closest(o, d, 0.f, kInf, 0, h)) continue;
                    V3 q = o + d * h.t;
                    if (q.z < 0.f) continue; // su altı
                    Pixel& p = gb[i];
                    p.prim = h.prim;
                    p.depth = h.t;
                    p.n = h.n;
                    p.cut = h.inCut;
                    hits[i] = h;
                    Shade(q, h.n, sc.prims[static_cast<size_t>(h.prim)], static_cast<uint32_t>(i) * 2654435761u + 17u, p);
                }
            });
            if (pool.Cancelled()) return false;

            // 2) kenar korumalı yumuşatma (yalnızca ışık; doku keskin kalır)
            std::vector<Pixel> tmp(N);
            for (int pass = 0; pass < 4; pass++)
            {
                const int step = 1 << pass;
                ForRows(pool, H, [&](int y) {
                    for (int x = 0; x < W; x++)
                    {
                        size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                        const Pixel& c = gb[i];
                        tmp[i] = c;
                        if (c.prim < 0) continue;
                        V3 amb = c.amb * 4.f, lam = c.lamp * 4.f;
                        float key = c.key * 4.f, ws = 4.f, wk = 4.f, wl = 4.f;
                        float lumL = c.lamp.x + c.lamp.y + 0.05f;
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++)
                            {
                                if (!dx && !dy) continue;
                                int xx = x + dx * step, yy = y + dy * step;
                                if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                                const Pixel& s = gb[static_cast<size_t>(yy) * static_cast<size_t>(W) + static_cast<size_t>(xx)];
                                if (s.prim < 0 || s.cut != c.cut || Dot(s.n, c.n) < 0.94f) continue;
                                // aynı düzlemde mi? (izometrik ışınlarda derinlik düzlemde doğrusal değişir)
                                float den = c.n.x + c.n.y + c.n.z;
                                float ex = static_cast<float>(dx * step) / S, ey = static_cast<float>(dy * step) / S;
                                float hh = ex / (2.f * kIsoC);
                                float dq = (c.n.x * (ey + hh) + c.n.y * (ey - hh)) / (den > 0.05f ? den : 0.05f) * 1.7320508f;
                                if (fabsf(s.depth - c.depth - dq) > 0.08f + 0.02f * static_cast<float>(step)) continue;
                                float w = (dx && dy) ? 1.f : 2.f;
                                amb = amb + s.amb * w;
                                ws += w;
                                float wkk = w / (1.f + fabsf(s.key - c.key) * (pass ? 26.f : 5.f));
                                key += s.key * wkk;
                                wk += wkk;
                                float wll = w / (1.f + fabsf(s.lamp.x + s.lamp.y - c.lamp.x - c.lamp.y) / lumL * 5.f);
                                lam = lam + s.lamp * wll;
                                wl += wll;
                            }
                        tmp[i].amb = amb * (1.f / ws);
                        tmp[i].key = key / wk;
                        tmp[i].lamp = lam * (1.f / wl);
                    }
                });
                gb.swap(tmp);
                if (pool.Cancelled()) return false;
            }
            std::vector<Pixel>().swap(tmp);

            // 3) renk + kenar yumuşatma (yalnızca kenar piksellerinde 4×4 ışın)
            L.base.Size(W, H);
            L.light.Size(W, H);
            if (wantFront) L.front.Size(W, H);
            std::vector<V3> dayC;
            std::vector<float> dayA;
            if (wantDay) { dayC.assign(N, V3{}); dayA.assign(N, 0.f); }

            ForRows(pool, H, [&](int y) {
                for (int x = 0; x < W; x++)
                {
                    size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                    const Pixel& c = gb[i];
                    bool edge = false;
                    for (int dy = -1; dy <= 1 && !edge; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                        {
                            int xx = x + dx, yy = y + dy;
                            if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                            const Pixel& s = gb[static_cast<size_t>(yy) * static_cast<size_t>(W) + static_cast<size_t>(xx)];
                            if (s.prim != c.prim || s.cut != c.cut || (c.prim >= 0 && Dot(s.n, c.n) < 0.97f)) { edge = true; break; }
                        }
                    if (c.prim < 0 && !edge) continue;

                    const int n = edge ? 4 : 1;
                    V3 nightS, litS, dayS, frontS;
                    float cov = 0.f, covF = 0.f;
                    for (int sy = 0; sy < n; sy++)
                        for (int sx = 0; sx < n; sx++)
                        {
                            V3 o, d;
                            float fx = (static_cast<float>(sx) + 0.5f) / static_cast<float>(n), fy = (static_cast<float>(sy) + 0.5f) / static_cast<float>(n);
                            Ray(static_cast<float>(x) + fx, static_cast<float>(y) + fy, o, d);
                            Hit h;
                            if (!edge) h = hits[i];
                            else if (!sc.Closest(o, d, 0.f, kInf, 0, h)) continue;
                            V3 q = o + d * h.t;
                            if (q.z < 0.f) continue;
                            const Prim& p = sc.prims[static_cast<size_t>(h.prim)];
                            // en uygun komşunun ışığını kullan
                            const Pixel* best = &c;
                            Pixel fresh;
                            if (edge)
                            {
                                float bs = kInf;
                                best = nullptr;
                                for (int dy = -1; dy <= 1; dy++)
                                    for (int dx = -1; dx <= 1; dx++)
                                    {
                                        int xx = x + dx, yy = y + dy;
                                        if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                                        const Pixel& s = gb[static_cast<size_t>(yy) * static_cast<size_t>(W) + static_cast<size_t>(xx)];
                                        if (s.prim < 0) continue;
                                        float dn = Dot(s.n, h.n);
                                        if (dn < 0.6f) continue;
                                        float e = (1.f - dn) * 4.f + fabsf(s.depth - h.t) + (s.prim != h.prim ? 0.15f : 0.f) + (s.cut != h.inCut ? 0.5f : 0.f) + 0.05f * static_cast<float>(dx * dx + dy * dy);
                                        if (e < bs) { bs = e; best = &s; }
                                    }
                                if (!best || bs > 0.9f)
                                {
                                    Shade(q, h.n, p, static_cast<uint32_t>(i * 16 + static_cast<size_t>(sy * 4 + sx)) * 2654435761u, fresh);
                                    best = &fresh;
                                }
                            }
                            Out r = Resolve(p, h, q, *best);
                            V3 a = Tone(r.night), b = Tone(r.night + r.lamp);
                            nightS = nightS + a;
                            litS = litS + (b - a);
                            cov += 1.f;
                            if (wantDay) dayS = dayS + Tone(r.day + r.dayLamp);
                            if (p.front) { frontS = frontS + a + (b - a) * 0.8f; covF += 1.f; }
                        }
                    if (cov <= 0.f) continue;
                    float k = 1.f / static_cast<float>(n * n);
                    float dz = Hash01(x, y, 5) - 0.5f;
                    L.base.Put(x, y, nightS * k, cov * k, dz * 0.8f);
                    L.light.Put(x, y, litS * k, 0.f, 0.f);
                    if (wantFront && covF > 0.f) L.front.Put(x, y, frontS * k, covF * k);
                    if (wantDay) { dayC[i] = dayS * k; dayA[i] = cov * k; }
                }
            });
            if (pool.Cancelled()) return false;

            if (wantDay)
            {
                // her sütunda yapının suya değdiği satır; altı boş (köprü altı) sütunlar komşulardan doldurulur
                std::vector<float> wl(static_cast<size_t>(W), -1.f);
                for (int x = 0; x < W; x++)
                    for (int y = H - 1; y >= 0; y--)
                    {
                        size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                        if (gb[i].prim < 0) continue;
                        V3 o, d;
                        Ray(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, o, d);
                        float z = o.z + d.z * hits[i].t;
                        if (z < 0.20f) wl[static_cast<size_t>(x)] = static_cast<float>(y) + z * S;
                        break;
                    }
                int last = -1;
                for (int x = 0; x < W; x++)
                {
                    if (wl[static_cast<size_t>(x)] < 0.f) continue;
                    if (last >= 0 && x - last > 1)
                        for (int k = last + 1; k < x; k++)
                            wl[static_cast<size_t>(k)] = wl[static_cast<size_t>(last)] + (wl[static_cast<size_t>(x)] - wl[static_cast<size_t>(last)]) * static_cast<float>(k - last) / static_cast<float>(x - last);
                    last = x;
                }
                Mirror(pool, W, H, dayC, dayA, wl, L.day);
                L.day.Crop();
            }
            L.base.Crop();
            L.light.Crop();
            if (wantFront) L.front.Crop();
            return true;
        }

        // Yansıma: her sütun kendi su çizgisine göre ters çevrilir. Ön cephelerde gerçek yansımayla aynıdır,
        // imkânsız bağlantılar da suda kopmaz.
        void Mirror(Pool& pool, int W, int H, const std::vector<V3>& c, const std::vector<float>& a, const std::vector<float>& wl, Image& out) const
        {
            out.Size(W, H);
            ForRows(pool, H, [&](int y) {
                for (int x = 0; x < W; x++)
                {
                    float w = wl[static_cast<size_t>(x)], below = static_cast<float>(y) - w;
                    if (w < 0.f || below <= -1.f) continue;
                    float src = w - (below - 0.5f) * 1.12f;
                    int y0 = static_cast<int>(floorf(src));
                    if (y0 < 1) continue;
                    float f = src - static_cast<float>(y0);
                    size_t i = static_cast<size_t>(y0) * static_cast<size_t>(W) + static_cast<size_t>(x);
                    size_t j = i + static_cast<size_t>(y0 + 1 < H ? W : 0);
                    V3 col = Mix(c[i], c[j], f);
                    float al = a[i] + (a[j] - a[i]) * f;
                    float fade = 1.f - 0.62f * Smooth(0.f, 9.5f, below / S) - 0.38f * Smooth(7.f, 14.5f, below / S);
                    float k = 0.66f * fade;
                    // derine indikçe suyun rengi baskın gelir, kıyı çizgisinde ince temas gölgesi
                    float shore = expf(-below / S * 5.f) * 0.42f;
                    col = col * (1.f - shore);
                    out.Put(x, y, col * k, al * k, Hash01(x, y, 9) - 0.5f);
                }
            });
        }
    };
}
