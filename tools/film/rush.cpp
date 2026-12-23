// "Anpfiff": the Vienna Imperials film. A small CPU path tracer; the shots and the ball simulation are in film.inc.
//   render:  ./rush frames <first> <last> <outdir> [--w 1920 --h 1080 --spp 14]
//   grade :  ./rush grade  <first> <last> <indir> <outdir>
//   still :  ./rush still  <shot name> <out.ppm> [--w .. --h .. --spp ..]
// Lengths are metres. x runs along the throw, z along the centre line, y is up.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>
#include <immintrin.h>

// ---- Open Image Denoise, C API -------------------------------------------------------------------------------
extern "C" {
typedef struct OIDNDeviceImpl *OIDNDevice;
typedef struct OIDNFilterImpl *OIDNFilter;
typedef struct OIDNBufferImpl *OIDNBuffer;
OIDNDevice oidnNewDevice(int type);
void oidnCommitDevice(OIDNDevice);
int oidnGetDeviceError(OIDNDevice, const char **);
OIDNFilter oidnNewFilter(OIDNDevice, const char *);
void oidnSetSharedFilterImage(OIDNFilter, const char *, void *, int fmt, size_t w, size_t h, size_t off, size_t px,
                              size_t row);
void oidnSetFilterBool(OIDNFilter, const char *, bool);
void oidnCommitFilter(OIDNFilter);
void oidnExecuteFilter(OIDNFilter);
void oidnReleaseFilter(OIDNFilter);
}

// ---- maths ---------------------------------------------------------------------------------------------------
typedef float F;
struct V {
  F x, y, z;
  V(F a = 0) : x(a), y(a), z(a) {}
  V(F a, F b, F c) : x(a), y(b), z(c) {}
  F operator[](int i) const { return (&x)[i]; }
};
static inline V operator+(V a, V b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
static inline V operator-(V a, V b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
static inline V operator*(V a, V b) {
  return {a.x * b.x, a.y * b.y, a.z * b.z};
}
static inline V operator*(V a, F s) {
  return {a.x * s, a.y * s, a.z * s};
}
static inline V operator*(F s, V a) {
  return a * s;
}
static inline V operator/(V a, F s) {
  return a * (1 / s);
}
static inline V &operator+=(V &a, V b) {
  a = a + b;
  return a;
}
static inline F dot(V a, V b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline V cross(V a, V b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline F len(V a) {
  return std::sqrt(dot(a, a));
}
static inline V norm(V a) {
  return a / std::max(1e-12f, len(a));
}
static inline F clampf(F v, F a, F b) {
  return v < a ? a : v > b ? b : v;
}
static inline F mix(F a, F b, F t) {
  return a + (b - a) * t;
}
static inline V mix(V a, V b, F t) {
  return a + (b - a) * t;
}
static inline F smooth(F a, F b, F x) {
  F t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
static inline F lum(V c) {
  return .2126f * c.x + .7152f * c.y + .0722f * c.z;
}
static const F PI = 3.14159265358979f;
static F srgb(F c) {
  return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
}
static V hex(uint32_t h) {
  return {srgb((h >> 16 & 255) / 255.f), srgb((h >> 8 & 255) / 255.f), srgb((h & 255) / 255.f)};
}

struct Q {
  F w, x, y, z;
};
static Q qaxis(V a, F t) {
  a = norm(a);
  F s = std::sin(t / 2);
  return {std::cos(t / 2), a.x * s, a.y * s, a.z * s};
}
static Q operator*(Q a, Q b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
static V rot(Q q, V v) {
  V u(q.x, q.y, q.z);
  V t = cross(u, v) * 2.f;
  return v + t * q.w + cross(u, t);
}
static Q conj(Q q) {
  return {q.w, -q.x, -q.y, -q.z};
}

struct Rng {
  uint64_t s;
  // The seed is hashed first: neighbouring pixels must not get related streams, or blurred edges show a dot pattern.
  explicit Rng(uint64_t k) {
    k += 0x9E3779B97F4A7C15ull;
    k = (k ^ (k >> 30)) * 0xBF58476D1CE4E5B9ull;
    k = (k ^ (k >> 27)) * 0x94D049BB133111EBull;
    s = k ^ (k >> 31);
    next();
  }
  uint32_t next() {
    uint64_t o = s;
    s = o * 6364136223846793005ull + 1442695040888963407ull;
    uint32_t x = uint32_t(((o >> 18) ^ o) >> 27), r = uint32_t(o >> 59);
    return (x >> r) | (x << ((32 - r) & 31));
  }
  F u() { return (next() >> 8) * 5.9604645e-8f; }
};

static inline F h3(int x, int y, int z) {
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return h * 2.3283064e-10f;
}
static F noise(V p) {
  F fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
  int x = int(fx), y = int(fy), z = int(fz);
  F a = p.x - fx, b = p.y - fy, c = p.z - fz;
  a = a * a * (3 - 2 * a);
  b = b * b * (3 - 2 * b);
  c = c * c * (3 - 2 * c);
  return mix(mix(mix(h3(x, y, z), h3(x + 1, y, z), a), mix(h3(x, y + 1, z), h3(x + 1, y + 1, z), a), b),
             mix(mix(h3(x, y, z + 1), h3(x + 1, y, z + 1), a), mix(h3(x, y + 1, z + 1), h3(x + 1, y + 1, z + 1), a), b),
             c);
}
static F fbm(V p, int o) {
  F s = 0, a = .5f;
  for (int i = 0; i < o; i++) {
    s += a * noise(p);
    p = p * 2.03f + V(17.1f, 9.2f, 5.7f);
    a *= .5f;
  }
  return s;
}

// ---- images --------------------------------------------------------------------------------------------------
struct Img {
  int w = 0, h = 0;
  std::vector<uint8_t> d;
  void load(const char *f) {
    std::ifstream i(f, std::ios::binary);
    if (!i) {
      fprintf(stderr, "missing %s\n", f);
      exit(1);
    }
    uint32_t hd[2];
    i.read((char *)hd, 8);
    w = hd[0];
    h = hd[1];
    d.resize(size_t(w) * h * 4);
    i.read((char *)d.data(), d.size());
  }
  // bilinear, premultiplied in linear light; returns alpha
  F at(F u, F v, V &c) const {
    if (u < 0 || v < 0 || u >= 1 || v >= 1) return 0;
    F x = u * w - .5f, y = v * h - .5f;
    int X = int(std::floor(x)), Y = int(std::floor(y));
    F a = x - X, b = y - Y;
    V s;
    F al = 0;
    for (int j = 0; j < 2; j++)
      for (int i = 0; i < 2; i++) {
        int px = std::min(std::max(X + i, 0), w - 1), py = std::min(std::max(Y + j, 0), h - 1);
        const uint8_t *p = &d[(size_t(py) * w + px) * 4];
        F k = (i ? a : 1 - a) * (j ? b : 1 - b) * p[3] / 255.f;
        al += k;
        s += V(lut[p[0]], lut[p[1]], lut[p[2]]) * k;
      }
    if (al > 1e-4f) c = s / al;
    return al;
  }
  static F lut[256];
};
F Img::lut[256];
static Img artFloor, artWall, artPrint;

// ---- the hall ------------------------------------------------------------------------------------------------
static const F HX = 13, HZ = 8, HY = 6.6f, R = .0889f;
enum Mat { FLOOR, WALLX, WALLZ, CEIL, BALL, WOOD, STEEL, MAT_BLUE, LIGHT, EXIT, DUST };
struct Box {
  V a, b;
  int m;
  int light = -1;
};
static std::vector<Box> boxes;
struct Light {
  V c;
  F hx, hz;
  int row;
};  // facing down
static std::vector<Light> lights;
static bool exitSign = true;  // off for the closing still
static const V EXITC(-HX + .05f, 2.75f, 5.6f);

struct alignas(16) Node {
  V a;
  int l;
  V b;
  int r;
  int first, n, pad[2];
};
struct Tree {
  std::vector<Node> bvh;
  std::vector<int> order;
  int build(int s, int e);
};
static Tree full, shade;  // everything / only what can visibly shadow the floor
int Tree::build(int s, int e) {
  Node n;
  n.a = V(1e9f);
  n.b = V(-1e9f);
  for (int i = s; i < e; i++) {
    Box &b = boxes[order[i]];
    n.a = {std::min(n.a.x, b.a.x), std::min(n.a.y, b.a.y), std::min(n.a.z, b.a.z)};
    n.b = {std::max(n.b.x, b.b.x), std::max(n.b.y, b.b.y), std::max(n.b.z, b.b.z)};
  }
  int id = int(bvh.size());
  n.l = n.r = -1;
  n.first = s;
  n.n = e - s;
  bvh.push_back(n);
  if (e - s > 3) {
    V d = n.b - n.a;
    int ax = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
    int m = (s + e) / 2;
    std::nth_element(order.begin() + s, order.begin() + m, order.begin() + e,
                     [&](int i, int j) { return boxes[i].a[ax] + boxes[i].b[ax] < boxes[j].a[ax] + boxes[j].b[ax]; });
    int l = build(s, m), r = build(m, e);
    bvh[id].l = l;
    bvh[id].r = r;
    bvh[id].n = 0;
  }
  return id;
}

static void box(V a, V b, int m) {
  boxes.push_back({{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)},
                   {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)},
                   m});
}
static void hall() {
  // ceiling beams along z, strip lights hung between them
  for (int i = -9; i <= 9; i++)
    box({i * 1.4f - .09f, HY - .62f, -HZ}, {i * 1.4f + .09f, HY, HZ}, CEIL);
  F rows[4] = {-9.9f, -4.3f, 4.3f, 9.9f};
  for (int r = 0; r < 4; r++)
    for (int k = 0; k < 4; k++) {
      Light L;
      L.c = {rows[r], HY - .5f, -5.7f + k * 3.8f};
      L.hx = .11f;
      L.hz = .85f;
      L.row = k;
      int id = int(lights.size());
      lights.push_back(L);
      boxes.push_back({L.c - V(L.hx, 0, L.hz), L.c + V(L.hx, .02f, L.hz), LIGHT, id});
      box(L.c - V(L.hx + .04f, -.02f, L.hz + .04f), L.c + V(L.hx + .04f, .1f, L.hz + .04f), STEEL);
    }
  // wall bars on both long walls, near the ends
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 5; k++) {
      F x0 = s * (4.2f + k * 1.0f), z = -HZ;
      for (int side = 0; side < 2; side++)
        box({x0 + side * .95f, 0, z}, {x0 + side * .95f + .045f, 2.75f, z + .16f}, WOOD);
      for (int j = 0; j < 14; j++)
        box({x0, .28f + j * .18f, z + .08f}, {x0 + .95f, .315f + j * .18f, z + .125f}, WOOD);
    }
  // benches along the far wall, crash mats
  for (int k = -1; k <= 1; k++) {
    box({k * 2.6f - 1.05f, .33f, -HZ + .35f}, {k * 2.6f + 1.05f, .37f, -HZ + .65f}, WOOD);
    for (int e = -1; e <= 1; e += 2)
      box({k * 2.6f + e * .85f - .03f, 0, -HZ + .38f}, {k * 2.6f + e * .85f + .03f, .33f, -HZ + .62f}, STEEL);
  }
  box({-12.6f, 0, -7.6f}, {-10.4f, .62f, -5.2f}, MAT_BLUE);
  box({-12.5f, .62f, -7.5f}, {-10.5f, .95f, -5.3f}, MAT_BLUE);
  if (exitSign) box(EXITC - V(.02f, .1f, .22f), EXITC + V(.02f, .1f, .22f), EXIT);
  for (size_t i = 0; i < boxes.size(); i++) {
    full.order.push_back(int(i));
    if (boxes[i].b.y < 5) shade.order.push_back(int(i));
  }
  full.build(0, int(full.order.size()));
  shade.build(0, int(shade.order.size()));
}

// ---- moving things -------------------------------------------------------------------------------------------
struct Ball {
  V p;
  Q q{1, 0, 0, 0};
  V ax{0, 1, 0};
  F s = 1;
  int red = 0;
};  // s: scale along ax (squash), volume kept
struct Cam {
  V o, t;
  F fov = 40, foc = 3, ap = 0;
  V up{0, 1, 0};
};
struct Speck {
  V p;
  F r;
};
struct State {
  Cam cam;
  std::vector<Ball> balls;
  std::vector<Speck> dust;
  F lit[4] = {1, 1, 1, 1};
  F expo = 1;
  bool art = true;
};

struct Hit {
  F t = 1e9f;
  V p, n, gn;
  int m = -1, id = -1;
  V l;
};
struct World {
  const State *a, *b;
};  // shutter open / close
static Ball lerpBall(const Ball &a, const Ball &b, F t) {
  Ball r = a;
  r.p = mix(a.p, b.p, t);
  r.s = mix(a.s, b.s, t);
  r.ax = norm(mix(a.ax, b.ax, t));
  F d = a.q.w * b.q.w + a.q.x * b.q.x + a.q.y * b.q.y + a.q.z * b.q.z, k = d < 0 ? -1.f : 1.f;
  Q q{mix(a.q.w, b.q.w * k, t), mix(a.q.x, b.q.x * k, t), mix(a.q.y, b.q.y * k, t), mix(a.q.z, b.q.z * k, t)};
  F n = 1 / std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  r.q = {q.w * n, q.x * n, q.y * n, q.z * n};
  return r;
}

struct Scene {
  Ball balls[12];
  int n;
  const std::vector<Speck> *d0, *d1;
  F tm;
  V da, db;
  bool dust;
  const State *st;
};
static bool aabb(V a, V b, V o, V id, F tmax) {
  F t0 = (a.x - o.x) * id.x, t1 = (b.x - o.x) * id.x;
  F lo = std::min(t0, t1), hi = std::max(t0, t1);
  t0 = (a.y - o.y) * id.y;
  t1 = (b.y - o.y) * id.y;
  lo = std::max(lo, std::min(t0, t1));
  hi = std::min(hi, std::max(t0, t1));
  t0 = (a.z - o.z) * id.z;
  t1 = (b.z - o.z) * id.z;
  lo = std::max(lo, std::min(t0, t1));
  hi = std::min(hi, std::max(t0, t1));
  return hi >= std::max(lo, 0.f) && lo < tmax;
}

static inline bool slab(const Node &n, __m128 o, __m128 id, F tmax) {
  __m128 t0 = _mm_mul_ps(_mm_sub_ps(_mm_load_ps(&n.a.x), o), id),
         t1 = _mm_mul_ps(_mm_sub_ps(_mm_load_ps(&n.b.x), o), id);
  __m128 lo = _mm_min_ps(t0, t1), hi = _mm_max_ps(t0, t1);
  F l = std::max(std::max(_mm_cvtss_f32(lo), _mm_cvtss_f32(_mm_shuffle_ps(lo, lo, 1))),
                 std::max(_mm_cvtss_f32(_mm_movehl_ps(lo, lo)), 0.f)),
    h = std::min(std::min(_mm_cvtss_f32(hi), _mm_cvtss_f32(_mm_shuffle_ps(hi, hi, 1))),
                 std::min(_mm_cvtss_f32(_mm_movehl_ps(hi, hi)), tmax));
  return h >= l;
}

static bool trace(const Scene &S, V o, V d, Hit &h, bool any) {
  V id(1 / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y),
       1 / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z));
  if (!any) {  // room shell, from the inside
    F ty = d.y < 0 ? (0 - o.y) * id.y : (HY - o.y) * id.y, tx = d.x < 0 ? (-HX - o.x) * id.x : (HX - o.x) * id.x,
      tz = d.z < 0 ? (-HZ - o.z) * id.z : (HZ - o.z) * id.z;
    if (ty > 1e-4f && ty < h.t) {
      h.t = ty;
      h.m = d.y < 0 ? FLOOR : CEIL;
      h.n = V(0, d.y < 0 ? 1.f : -1.f, 0);
    }
    if (tx > 1e-4f && tx < h.t) {
      h.t = tx;
      h.m = WALLX;
      h.n = V(d.x < 0 ? 1.f : -1.f, 0, 0);
    }
    if (tz > 1e-4f && tz < h.t) {
      h.t = tz;
      h.m = WALLZ;
      h.n = V(0, 0, d.z < 0 ? 1.f : -1.f);
    }
  }
  for (int i = 0; i < S.n; i++) {
    const Ball &b = S.balls[i];
    V oc = o - b.p;
    F big = R * 1.35f, bb = dot(oc, d), cc = dot(oc, oc) - big * big;
    if (cc > 0 && (bb > 0 || bb * bb < cc)) continue;
    F sa = b.s, sp = 1 / std::sqrt(b.s);
    F oa = dot(oc, b.ax), da = dot(d, b.ax);
    V O = (oc - b.ax * oa) / sp + b.ax * (oa / sa), D = (d - b.ax * da) / sp + b.ax * (da / sa);
    F A = dot(D, D), B = dot(O, D), C = dot(O, O) - R * R, q = B * B - A * C;
    if (q < 0) continue;
    q = std::sqrt(q);
    F t = (-B - q) / A;
    if (t < 1e-4f) t = (-B + q) / A;
    if (t < 1e-4f || t >= h.t) continue;
    if (any) return true;
    V L = O + D * t;
    F la = dot(L, b.ax);
    h.t = t;
    h.m = BALL;
    h.id = i;
    h.n = norm((L - b.ax * la) / sp + b.ax * (la / sa));
    h.l = rot(conj(b.q), L / R);
  }
  if (S.dust && aabb(S.da, S.db, o, id, h.t))
    for (size_t i = 0; i < S.d0->size(); i++) {
      const Speck &a = (*S.d0)[i], &c = (*S.d1)[i];
      V p = mix(a.p, c.p, S.tm);
      V oc = o - p;
      F B = dot(oc, d), C = dot(oc, oc) - a.r * a.r, q = B * B - C;
      if (q < 0) continue;
      F t = -B - std::sqrt(q);
      if (t < 1e-3f || t >= h.t) continue;
      if (any) return true;
      h.t = t;
      h.m = DUST;
      h.n = norm(oc + d * t);
    }
  const Tree &T = any ? shade : full;
  const Node *bvh = T.bvh.data();
  const int *order = T.order.data();
  __m128 mo = _mm_setr_ps(o.x, o.y, o.z, 0), mi = _mm_setr_ps(id.x, id.y, id.z, 0);
  int st[48], sp = 0;
  st[sp++] = 0;
  while (sp) {
    const Node &n = bvh[st[--sp]];
    if (!slab(n, mo, mi, h.t)) continue;
    if (n.l >= 0) {
      st[sp++] = n.l;
      st[sp++] = n.r;
      continue;
    }
    for (int k = 0; k < n.n; k++) {
      const Box &b = boxes[order[n.first + k]];
      V t0 = (b.a - o) * id, t1 = (b.b - o) * id;
      V lo(std::min(t0.x, t1.x), std::min(t0.y, t1.y), std::min(t0.z, t1.z)),
          hi(std::max(t0.x, t1.x), std::max(t0.y, t1.y), std::max(t0.z, t1.z));
      F a = std::max(lo.x, std::max(lo.y, lo.z)), e = std::min(hi.x, std::min(hi.y, hi.z));
      if (e < a || a < 1e-4f || a >= h.t) continue;
      if (any) {
        return true;
      }
      h.t = a;
      h.m = b.m;
      h.id = b.light;
      h.n = a == lo.x   ? V(d.x < 0 ? 1.f : -1.f, 0, 0)
            : a == lo.y ? V(0, d.y < 0 ? 1.f : -1.f, 0)
                        : V(0, 0, d.z < 0 ? 1.f : -1.f);
    }
  }
  return h.m >= 0 && !any;
}

// ---- surfaces ------------------------------------------------------------------------------------------------
struct Surf {
  V alb;
  F rough = .6f, f0 = .04f, coat = 1;
  V emit;
};
static F line(F d, F w) {
  return 1 - smooth(w / 2 - .003f, w / 2 + .003f, std::fabs(d));
}
static V plywood(F u, F v, F y, F &rough, bool fine_) {
  const F pw = 1.25f, ph = 2.15f;
  F pu = std::floor(u / pw), pv = std::floor(v / ph), fu = u - pu * pw, fv = v - pv * ph;
  F tone = h3(int(pu), int(pv), 3);
  if (!fine_) {
    rough = .42f;
    return mix(hex(0xB9812F), hex(0xD9A650), .5f) * (.80f + .26f * tone);
  }
  F grain = fbm(V(u * 2.2f + tone * 40, v * .55f, tone * 13), 4), fine = noise(V(u * 90, v * 2.4f, tone * 9)),
    flame = std::sin((fbm(V(u * .8f + tone * 9, v * .35f, 2), 3) * 9 + u * 1.5f) * 6.283f) * .5f + .5f;
  V c = mix(hex(0xB9812F), hex(0xD9A650), clampf(grain * .9f + flame * .28f + fine * .14f - .12f, 0, 1)) *
        (.82f + .26f * tone);
  if (y > 3.35f) {
    F du = u - std::floor(u / .032f) * .032f - .016f, dv = v - std::floor(v / .032f) * .032f - .016f;
    c = c * mix(.72f, 1.f, smooth(.004f, .008f, std::sqrt(du * du + dv * dv))) * .84f;
  }
  F e = std::min(std::min(fu, pw - fu), std::min(fv, ph - fv));
  c = c * mix(.16f, 1, smooth(.0015f, .006f, e));
  rough = .42f;
  return c;
}

static V clearFloorArt(V p, V c, bool art) {
  if (!art) return c;
  F u = (p.z + 3.2f) / 6.4f, v = (1.8f - p.x) / 3.6f;
  V t;
  F a = artFloor.at(u, v, t);
  return a > 0 ? mix(c, t * .86f, a) : c;
}

static Surf surface(const Scene &S, Hit &h, V d, bool fine) {
  Surf s;
  V p = h.p;
  h.gn = h.n;
  switch (h.m) {
    case FLOOR: {
      V c = mix(hex(0x4C93CB), hex(0x5FA3D6), fine ? fbm(V(p.x * .7f, 0, p.z * .7f), 3) : .45f);
      if (fine) c = c * (.95f + .08f * noise(V(p.x * 260, 1, p.z * 260)));
      V black = hex(0x1B2230), white = hex(0xE9EDF2), green = hex(0x3C9A4A), red = hex(0xC0203A);
      F r = std::sqrt(p.x * p.x + p.z * p.z);
      c = mix(c, green, std::max(line(std::fabs(p.z) - 6.1f, .04f), line(std::fabs(p.x) - 6.7f, .04f)) * .85f);
      c = mix(c, black, std::max(line(std::fabs(p.x) - 11.4f, .05f), line(std::fabs(p.z) - 7.2f, .05f)) * .9f);
      c = mix(c, red, line(std::fabs(p.x) - 4.4f, .04f) * (std::fabs(p.z) < 5.2f ? .85f : 0));
      c = mix(c, black, line(r - 3.75f, .05f) * .9f);
      c = mix(c, white, line(std::fabs(p.x) - 9.f, .05f) * .95f);
      c = mix(c, white, line(std::fabs(p.z) - 4.5f, .05f) * (std::fabs(p.x) < 9 ? .95f : 0));
      V cc = clearFloorArt(p, c, S.st->art);
      c = mix(cc, white, line(p.x, .05f));
      if (!fine) {
        s.alb = c;
        s.rough = .24f;
        s.f0 = .045f;
        break;
      }
      F scuff = smooth(.60f, .78f, fbm(V(p.x * 3.1f, 4, p.z * 1.2f), 4));
      s.alb = c * (1 - .05f * scuff);
      s.rough = .17f + .13f * scuff + .05f * noise(V(p.x * 6, 2, p.z * 6));
      s.f0 = .045f;
      F e = .02f, k = .0016f;
      V q(p.x * 3.2f, 0, p.z * 3.2f);
      F b0 = noise(q), bx = noise(q + V(e, 0, 0)), bz = noise(q + V(0, 0, e));
      h.n = norm(V(-(bx - b0) / e * k, 1, -(bz - b0) / e * k));
      break;
    }
    case WALLX: {
      s.alb = plywood(p.z + 40, p.y, p.y, s.rough, fine);
      F u = (p.z * (p.x > 0 ? 1.f : -1.f) + 6.5f) / 13.f, v = (4.55f - p.y) / 3.4f;
      V t;
      F a = artWall.at(u, v, t);
      s.alb = mix(s.alb, t * 1.2f + s.alb * .05f, a * .95f);
      break;
    }
    case WALLZ:
      s.alb = plywood(p.x + 40, p.y, p.y, s.rough, fine);
      break;
    case CEIL:
      s.alb = hex(0x9AA9B4) * .7f;
      s.rough = .8f;
      break;
    case WOOD:
      s.alb = mix(hex(0xA8702E), hex(0xC78E46), noise(V(p.x * 3, p.y * 60, p.z * 40)));
      s.rough = .35f;
      break;
    case STEEL:
      s.alb = hex(0x7F8FA0) * .6f;
      s.rough = .35f;
      s.f0 = .2f;
      break;
    case MAT_BLUE:
      s.alb = hex(0x1D4FA0);
      s.rough = .5f;
      break;
    case DUST:
      s.alb = V(.75f, .8f, .85f);
      s.rough = .9f;
      break;
    case BALL: {
      const Ball &b = S.balls[h.id];
      V l = h.l;
      V base = b.red ? hex(0xE0184A) : hex(0xFFE21A);
      if (!fine) {
        s.alb = base * .95f;
        s.rough = .4f;
        break;
      }
      F mott = fbm(l * 5.f, 3);
      s.alb = base * (.93f + .12f * mott);
      F u = l.x * .62f + .5f, v = .5f - l.y * .62f;
      V t;
      F a = artPrint.at(l.z > 0 ? u : 1 - u, v, t) * smooth(.25f, .45f, std::fabs(l.z));
      s.alb = mix(s.alb, hex(0x0C1226), a * .93f);
      // moulding seam and the leathery skin of a coated foam ball
      s.rough = .40f;
      s.f0 = .045f;
      auto H = [&](V q) {
        F w = 1 - std::fabs(noise(q * 26.f) * 2 - 1);
        return noise(q * 7.f) * .010f + w * w * .0042f + noise(q * 120.f) * .0011f -
               .007f * std::exp(-(q.y * q.y) / .00012f);
      };
      F e = .004f, h0 = H(l);
      V g((H(l + V(e, 0, 0)) - h0) / e, (H(l + V(0, e, 0)) - h0) / e, (H(l + V(0, 0, e)) - h0) / e);
      g = g - l * dot(g, l);
      g = rot(b.q, g);
      h.n = norm(h.n - g * .85f);
      if (dot(h.n, d) > 0) h.n = h.gn;
      break;
    }
    default:
      break;
  }
  return s;
}

// ---- light transport -----------------------------------------------------------------------------------------
static const V LCOL(1.0f, .97f, .92f);
static void basis(V n, V &t, V &b) {
  F s = n.z >= 0 ? 1.f : -1.f, a = -1 / (s + n.z), c = n.x * n.y * a;
  t = V(1 + s * n.x * n.x * a, s * c, -s * n.x);
  b = V(c, s + n.y * n.y * a, -n.y);
}
static F ggxD(F nh, F a) {
  F a2 = a * a, d = nh * nh * (a2 - 1) + 1;
  return a2 / (PI * d * d);
}
static F smithV(F nl, F nv, F a) {
  F a2 = a * a;
  return .5f / (nl * std::sqrt(nv * nv * (1 - a2) + a2) + nv * std::sqrt(nl * nl * (1 - a2) + a2) + 1e-6f);
}
static F fres(F f0, F vh) {
  F m = 1 - vh, m2 = m * m;
  return f0 + (1 - f0) * m2 * m2 * m;
}
struct Bsdf {
  V f;
  F pdf;
};
static Bsdf eval(const Surf &s, V n, V v, V l, F ps) {
  F nl = dot(n, l), nv = std::max(1e-3f, dot(n, v));
  if (nl <= 0) return {V(0), 0};
  V hv = norm(v + l);
  F nh = std::max(0.f, dot(n, hv)), vh = std::max(1e-4f, dot(v, hv)), a = s.rough * s.rough;
  F D = ggxD(nh, a), fr = fres(s.f0, vh);
  V f = s.alb * ((1 - fr) / PI) + V(D * smithV(nl, nv, a) * fr);
  return {f * nl, ps * D * nh / (4 * vh) + (1 - ps) * nl / PI};
}
static F lightWeight(const Light &L, V p, V n, F pw) {
  V d = L.c - p;
  F r2 = dot(d, d), r = std::sqrt(r2);
  F c = dot(n, d) / r;
  c = std::max(c, .08f);
  return pw * std::max(.05f, d.y / r) * c / (r2 + .3f);
}

static V radiance(const Scene &S, V o, V d, Rng &g, V &aAlb, V &aN) {
  const State &st = *S.st;
  V L(0), T(1);
  F pdfB = 0;
  V pn, pp;
  bool first = true;
  F amb = (st.lit[0] + st.lit[1] + st.lit[2] + st.lit[3]) * .25f;
  F pw[4];
  for (int i = 0; i < 4; i++)
    pw[i] = st.lit[i] * 52.f;
  for (int dep = 0; dep < 4; dep++) {
    Hit h;
    if (!trace(S, o, d, h, false)) break;
    h.p = o + d * h.t;
    if (h.m == LIGHT) {
      V e = LCOL * pw[lights[h.id].row];
      if (d.y <= 0) e = V(0);
      F w = 1;
      if (dep) {
        const Light &q = lights[h.id];
        F sum = 0, wi = 0;
        for (size_t i = 0; i < lights.size(); i++) {
          F k = lightWeight(lights[i], pp, pn, pw[lights[i].row]);
          sum += k;
          if (int(i) == h.id) wi = k;
        }
        F pl = sum > 0 ? wi / sum * h.t * h.t / (std::max(1e-4f, d.y) * 4 * q.hx * q.hz) : 0;
        w = pdfB * pdfB / (pdfB * pdfB + pl * pl + 1e-12f);
      }
      V c = T * e * w;
      if (dep) {
        F m = std::max(c.x, std::max(c.y, c.z));
        if (m > 9) c = c * (9 / m);
      }
      L += c;
      if (first) {
        aAlb = V(1);
        aN = V(0, -1, 0);
      }
      break;
    }
    if (h.m == EXIT) {
      L += T * V(.05f, 1.f, .32f) * 1.6f;
      if (first) {
        aAlb = V(.3f, 1, .6f);
        aN = h.n;
      }
      break;
    }
    Surf s = surface(S, h, d, dep == 0);
    V v = d * -1.f;
    if (first) {
      aAlb = s.alb;
      aN = h.n;
      first = false;
    }
    F fv = fres(s.f0, std::max(0.f, dot(h.n, v))), ps = clampf(fv * 1.6f + .08f, .1f, .9f);
    if (dep == 3) {
      L += T * s.alb * LCOL * (amb * .27f);
      break;
    }
    V P = h.p + h.gn * 2e-4f;
    {  // one strip light, picked by its estimated contribution
      F w[16], sum = 0;
      for (int i = 0; i < 16; i++) {
        w[i] = lightWeight(lights[i], P, h.n, pw[lights[i].row]);
        sum += w[i];
      }
      if (sum > 1e-7f) {
        F u = g.u() * sum;
        int i = 0;
        while (i < 15 && u >= w[i])
          u -= w[i++];
        const Light &q = lights[i];
        V lp = q.c + V((g.u() * 2 - 1) * q.hx, 0, (g.u() * 2 - 1) * q.hz), ld = lp - P;
        F r2 = dot(ld, ld), r = std::sqrt(r2);
        ld = ld / r;
        F cl = ld.y;
        if (cl > 1e-3f && dot(ld, h.gn) > 0) {
          Bsdf b = eval(s, h.n, v, ld, ps);
          F pl = w[i] / sum * r2 / (cl * 4 * q.hx * q.hz);
          if (b.pdf > 0) {
            Hit sh;
            sh.t = r - 2e-3f;
            if (!trace(S, P, ld, sh, true)) {
              F mw = pl * pl / (pl * pl + b.pdf * b.pdf);
              V c = T * b.f * LCOL * (pw[q.row] * mw / pl);
              F m = std::max(c.x, std::max(c.y, c.z));
              if (dep && m > 9) c = c * (9 / m);
              L += c;
            }
          }
        }
      }
    }
    {  // the exit sign, as a small point source, keeps the dark hall readable
      V ld = EXITC + V(.1f, 0, 0) - P;
      F r2 = dot(ld, ld), r = std::sqrt(r2);
      ld = ld / r;
      if (exitSign && dot(ld, h.gn) > 0 && ld.x < 0) {
        Bsdf b = eval(s, h.n, v, ld, ps);
        if (b.pdf > 0) L += T * b.f * V(.05f, 1.f, .32f) * (.55f * -ld.x / (r2 + .05f));
      }
    }
    V t, bt;
    basis(h.n, t, bt);
    V l;
    F u1 = g.u(), u2 = g.u() * 2 * PI;
    if (g.u() < ps) {
      F a = s.rough * s.rough, ct = std::sqrt((1 - u1) / (1 + (a * a - 1) * u1)),
        sn = std::sqrt(std::max(0.f, 1 - ct * ct));
      V hv = t * (sn * std::cos(u2)) + bt * (sn * std::sin(u2)) + h.n * ct;
      l = hv * (2 * dot(v, hv)) - v;
    } else {
      F r = std::sqrt(u1);
      l = norm(t * (r * std::cos(u2)) + bt * (r * std::sin(u2)) + h.n * std::sqrt(1 - u1));
    }
    if (dot(l, h.gn) <= 1e-4f) break;
    Bsdf b = eval(s, h.n, v, l, ps);
    if (b.pdf <= 1e-6f) break;
    T = T * b.f / b.pdf;
    pdfB = b.pdf;
    pn = h.n;
    pp = P;
    o = P;
    d = l;
    F q = std::max(T.x, std::max(T.y, T.z));
    if (dep > 0) {
      F k = std::min(.95f, q);
      if (g.u() > k) break;
      T = T / k;
    }
  }
  return L;
}

#include "film.inc"

// ---- frame loop ----------------------------------------------------------------------------------------------
struct Opt {
  int w = 1920, h = 1080, spp = 40;
};
static OIDNDevice dev;
static void render(const State &A, const State &B, const Opt &o, int seed, std::vector<V> &out) {
  size_t N = size_t(o.w) * o.h;
  std::vector<V> col(N), alb(N), nrm(N);
  out.assign(N, V(0));
  std::atomic<int> row{0};
  V da(1e9f), db(-1e9f);
  for (auto *s : {&A, &B})
    for (auto &k : s->dust) {
      da = {std::min(da.x, k.p.x - k.r), std::min(da.y, k.p.y - k.r), std::min(da.z, k.p.z - k.r)};
      db = {std::max(db.x, k.p.x + k.r), std::max(db.y, k.p.y + k.r), std::max(db.z, k.p.z + k.r)};
    }
  auto work = [&] {
    int y;
    while ((y = row++) < o.h)
      for (int x = 0; x < o.w; x++) {
        size_t i = size_t(y) * o.w + x;
        Rng g((uint64_t(seed) << 34) ^ (uint64_t(i) * 2654435761u));
        V c, a, n;
        F l0 = g.u(), l1 = g.u();
        for (int s = 0; s < o.spp; s++) {
          F tm = (s + g.u()) / o.spp;
          Scene S;
          S.st = &A;
          S.n = int(A.balls.size());
          for (int k = 0; k < S.n; k++)
            S.balls[k] = lerpBall(A.balls[k], B.balls[k], tm);
          S.d0 = &A.dust;
          S.d1 = &B.dust;
          S.tm = tm;
          S.da = da;
          S.db = db;
          S.dust = !A.dust.empty();
          V co = mix(A.cam.o, B.cam.o, tm), ct = mix(A.cam.t, B.cam.t, tm), f = norm(ct - co),
            r = norm(cross(f, A.cam.up)), u = cross(r, f);
          F th = std::tan(mix(A.cam.fov, B.cam.fov, tm) * PI / 360);
          F px = ((x + g.u()) / o.w * 2 - 1) * th, py = (1 - (y + g.u()) / o.h * 2) * th * o.h / o.w;
          F foc = mix(A.cam.foc, B.cam.foc, tm);
          V fp = co + (f + r * px + u * py) * foc;
          // evenly spread lens points (R2 sequence), shifted at random for each pixel
          F l2 = l0 + s * .7548777f, l3 = l1 + s * .5698403f;
          F lr = A.cam.ap * std::sqrt(l2 - std::floor(l2)), la = (l3 - std::floor(l3)) * 2 * PI;
          V lo = co + r * (lr * std::cos(la)) + u * (lr * std::sin(la));
          V aa, an;
          V L = radiance(S, lo, norm(fp - lo), g, aa, an);
          if (!(L.x == L.x && L.y == L.y && L.z == L.z)) L = V(0);
          F m = std::max(L.x, std::max(L.y, L.z));
          if (m > 40) L = L * (40 / m);
          c += L;
          a += aa;
          n += an;
        }
        F k = 1.f / o.spp;
        col[i] = c * k;
        alb[i] = a * k;
        nrm[i] = n * k;
      }
  };
  std::vector<std::thread> th;
  int nt = std::max(1u, std::thread::hardware_concurrency());
  for (int i = 0; i < nt; i++)
    th.emplace_back(work);
  for (auto &t : th)
    t.join();
  // Clean the guide images first, so that their own noise does not end up in the picture.
  for (auto [name, img] : {std::pair{"albedo", &alb}, std::pair{"normal", &nrm}}) {
    OIDNFilter p = oidnNewFilter(dev, "RT");
    oidnSetSharedFilterImage(p, name, img->data(), 3, o.w, o.h, 0, 0, 0);
    oidnSetSharedFilterImage(p, "output", img->data(), 3, o.w, o.h, 0, 0, 0);
    oidnCommitFilter(p);
    oidnExecuteFilter(p);
    oidnReleaseFilter(p);
  }
  OIDNFilter f = oidnNewFilter(dev, "RT");
  oidnSetSharedFilterImage(f, "color", col.data(), 3, o.w, o.h, 0, 0, 0);
  oidnSetSharedFilterImage(f, "albedo", alb.data(), 3, o.w, o.h, 0, 0, 0);
  oidnSetSharedFilterImage(f, "normal", nrm.data(), 3, o.w, o.h, 0, 0, 0);
  oidnSetSharedFilterImage(f, "output", out.data(), 3, o.w, o.h, 0, 0, 0);
  oidnSetFilterBool(f, "hdr", true);
  oidnSetFilterBool(f, "cleanAux", true);
  oidnCommitFilter(f);
  oidnExecuteFilter(f);
  oidnReleaseFilter(f);
  const char *e;
  if (oidnGetDeviceError(dev, &e)) {
    fprintf(stderr, "oidn: %s\n", e);
    exit(1);
  }
}

// ---- grade ---------------------------------------------------------------------------------------------------
static F toneC(F x) {
  return clampf((x * (2.51f * x + .03f)) / (x * (2.43f * x + .59f) + .14f), 0, 1);
}
static void blur(std::vector<V> &a, int w, int h, F sig) {
  int r = int(sig * 2.6f) + 1;
  std::vector<F> k(r + 1);
  F s = 0;
  for (int i = 0; i <= r; i++) {
    k[i] = std::exp(-i * i / (2 * sig * sig));
    s += i ? 2 * k[i] : k[i];
  }
  for (auto &v : k)
    v /= s;
  std::vector<V> b(a.size());
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      V c;
      for (int i = -r; i <= r; i++)
        c += a[y * w + std::min(std::max(x + i, 0), w - 1)] * k[std::abs(i)];
      b[y * w + x] = c;
    }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      V c;
      for (int i = -r; i <= r; i++)
        c += b[std::min(std::max(y + i, 0), h - 1) * w + x] * k[std::abs(i)];
      a[y * w + x] = c;
    }
}
static void grade(std::vector<V> &im, int w, int h, F expo, int seed, std::vector<uint8_t> &out) {
  int bw = w / 4, bh = h / 4;
  std::vector<V> b(size_t(bw) * bh);
  for (int y = 0; y < bh; y++)
    for (int x = 0; x < bw; x++) {
      V c;
      for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
          c += im[size_t(y * 4 + j) * w + x * 4 + i];
      c = c / 16.f;
      F l = lum(c) * expo;
      b[y * bw + x] = c * (smooth(.9f, 3.5f, l) * .9f + .05f);
    }
  std::vector<V> b2 = b;
  F u = w / 1920.f;
  blur(b, bw, bh, 5 * u);
  blur(b2, bw, bh, 26 * u);
  out.resize(size_t(w) * h * 3);
  Rng g(seed + 77);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      F fx = clampf((x + .5f) / 4 - .5f, 0, bw - 1.001f), fy = clampf((y + .5f) / 4 - .5f, 0, bh - 1.001f);
      int X = int(fx), Y = int(fy);
      F a = fx - X, c = fy - Y;
      auto s = [&](std::vector<V> &q) {
        return mix(mix(q[Y * bw + X], q[Y * bw + X + 1], a), mix(q[(Y + 1) * bw + X], q[(Y + 1) * bw + X + 1], a), c);
      };
      V p = im[size_t(y) * w + x] + s(b) * .5f + s(b2) * .5f;
      F dx = (x + .5f) / w - .5f, dy = ((y + .5f) / h - .5f) * h / w;
      F vg = 1 - 1.15f * (dx * dx + dy * dy);
      p = p * (expo * vg * vg);
      F l = lum(p);
      p = mix(V(l), p, 1.12f);
      p = V(std::max(p.x, 0.f), std::max(p.y, 0.f), std::max(p.z, 0.f));
      V sh = V(.92f, .99f, 1.14f);
      p = p * mix(sh, V(1.03f, 1.f, .955f), smooth(0, .5f, l));
      V q(toneC(p.x * .82f), toneC(p.y * .82f), toneC(p.z * .82f));
      for (int k = 0; k < 3; k++) {
        F v = q[k];
        v = v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f;
        F n = (g.u() + g.u() - 1) * (.9f + 1.1f * (1 - v));
        out[(size_t(y) * w + x) * 3 + k] = uint8_t(clampf(v * 255 + n + .5f, 0, 255));
      }
    }
}
static void ppm(const std::string &f, const std::vector<uint8_t> &d, int w, int h) {
  std::ofstream o(f, std::ios::binary);
  o << "P6\n" << w << " " << h << "\n255\n";
  o.write((const char *)d.data(), d.size());
}

int main(int c, char **v) {
  for (int i = 0; i < 256; i++)
    Img::lut[i] = srgb(i / 255.f);
  std::vector<std::string> a;
  Opt o;
  for (int i = 1; i < c; i++) {
    std::string s = v[i];
    if (s == "--w")
      o.w = atoi(v[++i]);
    else if (s == "--h")
      o.h = atoi(v[++i]);
    else if (s == "--spp")
      o.spp = atoi(v[++i]);
    else
      a.push_back(s);
  }
  if (a.size() < 3) {
    fprintf(stderr, "usage: see the top of rush.cpp\n");
    return 1;
  }
  artFloor.load("floor.rgba");
  artWall.load("wall.rgba");
  artPrint.load("print.rgba");
  exitSign = !(a[0] == "still" && a[1] == "night");
  hall();
  simulate();
  if (a[0] == "cues") {
    cues(a[1]);
    return 0;
  }
  dev = oidnNewDevice(0);
  oidnCommitDevice(dev);
  std::vector<V> im;
  std::vector<uint8_t> px;
  if (a[0] == "still") {
    State A, B;
    F expo = still(a[1], A, B);
    render(A, B, o, 1, im);
    grade(im, o.w, o.h, expo, 1, px);
    ppm(a[2], px, o.w, o.h);
    return 0;
  }
  int f0 = atoi(a[1].c_str()), f1 = atoi(a[2].c_str()), step = a.size() > 5 ? atoi(a[5].c_str()) : 1;
  char fn[600];
  if (a[0] == "frames") {
    mkdir(a[3].c_str(), 0755);
    for (int f = f0; f <= f1; f += step) {
      snprintf(fn, 600, "%s/%04d.f16", a[3].c_str(), f);
      struct stat sb;
      if (!stat(fn, &sb)) continue;
      State A, B;
      frame(f, A, B);
      render(A, B, o, f + 1, im);
      std::vector<_Float16> q(im.size() * 3);
      for (size_t i = 0; i < im.size(); i++)
        for (int k = 0; k < 3; k++)
          q[i * 3 + k] = _Float16(std::min(im[i][k], 60000.f));
      std::string t = std::string(fn) + ".part";
      {
        std::ofstream w(t, std::ios::binary);
        int32_t hd[2] = {o.w, o.h};
        w.write((char *)hd, 8);
        w.write((char *)&A.expo, 4);
        w.write((char *)q.data(), q.size() * 2);
      }
      rename(t.c_str(), fn);
      printf("%d\n", f);
      fflush(stdout);
    }
    return 0;
  }
  if (a[0] == "grade") {
    mkdir(a[4].c_str(), 0755);
    for (int f = f0; f <= f1; f += step) {
      snprintf(fn, 600, "%s/%04d.f16", a[3].c_str(), f);
      std::ifstream r(fn, std::ios::binary);
      if (!r) {
        fprintf(stderr, "no %s\n", fn);
        continue;
      }
      int32_t hd[2];
      F ex;
      r.read((char *)hd, 8);
      r.read((char *)&ex, 4);
      std::vector<_Float16> q(size_t(hd[0]) * hd[1] * 3);
      r.read((char *)q.data(), q.size() * 2);
      im.resize(size_t(hd[0]) * hd[1]);
      for (size_t i = 0; i < im.size(); i++)
        im[i] = V(q[i * 3], q[i * 3 + 1], q[i * 3 + 2]);
      State A, B;
      frame(f, A, B);
      grade(im, hd[0], hd[1], A.expo, f, px);
      snprintf(fn, 600, "%s/%04d.ppm", a[4].c_str(), f);
      ppm(fn, px, hd[0], hd[1]);
    }
    return 0;
  }
  return 1;
}
