// The edit: four shots, 24 fps.
static const F FPS = 24, SHUTTER = .5f;
static const int SA = 0, SB = 72, SC = 132, SD = 192, END = 326;

static F bump(F t, F a, F b) {
  return t >= a && t < b ? 1.f : 0.f;
}
static F strike(F t) {
  return std::max(bump(t, 0, .045f) * .35f,
                  std::max(bump(t, .13f, .18f) * .6f, t >= .25f ? mix(.72f, 1.f, smooth(.25f, .7f, t)) : 0.f));
}  // a tube starting up
static F wob(F t, F s) {
  return (noise(V(t * 1.1f, s, 3)) - .5f) + .4f * (noise(V(t * 2.7f, s, 9)) - .5f);
}
static F ease(F x) {
  x = clampf(x, 0, 1);
  return x * x * x * (x * (x * 6 - 15) + 10);
}

// ---- foam-ball simulation for the hit --------------------------------------------------------------------------
struct Body {
  V p, v, w;
  Q q{1, 0, 0, 0};
  int red = 0;
  V ax{0, 1, 0};
  F s = 1;
};
static const int NB = 6;
static const F REC = 1e-4f;
static std::vector<Body> rec;
static int recN = 0;
static F tFloor = 0, tHit = 0;
static std::vector<F> hits;
static const F ROW = .42f;
static F rowZ(int i) {
  return (i - 2.5f) * ROW;
}
static Q rndq(int i) {
  return qaxis(V(h3(i, 1, 1) - .5f, h3(i, 2, 1) - .5f, h3(i, 3, 1) - .5f), h3(i, 4, 1) * 6.283f);
}
static Q faceq(F yaw, F pitch, F roll) {
  return qaxis(V(0, 1, 0), yaw) * qaxis(V(1, 0, 0), pitch) * qaxis(V(0, 0, 1), roll);
}  // print faces +z, then turned
static Q rowQ(int i) {
  return faceq(.35f - i * .22f + (h3(i, 5, 2) - .5f) * .9f, -.35f + (h3(i, 6, 2) - .5f) * .5f,
               (h3(i, 7, 2) - .5f) * 1.1f);
}
static void simulate() {
  Body b[NB];
  for (int i = 0; i < 5; i++) {
    b[i].p = V(0, R, rowZ(i));
    b[i].q = rowQ(i);
  }
  // thrown flat and hard at the last ball of the row
  b[5].red = 1;
  const F tf = .30f;
  const V hit(-.112f, .108f, rowZ(4) + .138f), v0(7.9f, -.4f, -8.4f);
  b[5].v = v0;
  b[5].p = hit - v0 * tf + V(0, 4.905f * tf * tf, 0);
  b[5].w = V(-22, 5, -24);
  b[5].q = faceq(.9f, .3f, .4f);
  const F dt = 2e-5f, m = .1f, k = 3600, c = 4.6f, I = .4f * m * R * R;
  const int steps = 65000;
  int each = int(REC / dt + .5f);
  std::vector<int> down(64, 0);
  for (int n = 0; n < steps; n++) {
    V f[NB], tq[NB];
    F worst[NB];
    V wa[NB];
    for (int i = 0; i < NB; i++) {
      f[i] = V(0, -9.81f * m, 0) - b[i].v * (len(b[i].v) * .0052f);
      worst[i] = 0;
      wa[i] = b[i].ax;
    }
    auto contact = [&](int i, int j, V nrm, F d, V vi) {
      V arm = nrm * -(R - d);
      V vc = vi + cross(b[i].w, arm);
      if (j >= 0) vc = vc - cross(b[j].w, nrm * (R - d));
      F vn = dot(vc, nrm), fn = std::max(0.f, k * d - c * vn);
      V vt = vc - nrm * vn;
      F s = len(vt);
      V ft = s > 1e-4f ? vt * (-std::min(.55f * fn, s * 9.f) / s) : V(0);
      V F1 = nrm * fn + ft;
      f[i] += F1;
      tq[i] += cross(arm, F1);
      if (j >= 0) {
        f[j] += F1 * -1.f;
        tq[j] += cross(nrm * (R - d), F1 * -1.f);
      }
      if (d > worst[i]) {
        worst[i] = d;
        wa[i] = nrm;
      }
      if (j >= 0 && d > worst[j]) {
        worst[j] = d;
        wa[j] = nrm;
      }
    };
    for (int i = 0; i < NB; i++) {
      F d = R - b[i].p.y;
      int key = i;
      if (d > 0) {
        if (!down[key] && len(b[i].v) > .8f && n > 100) {
          hits.push_back(n * dt);
          if (i == 5 && tFloor == 0) tFloor = n * dt;
        }
        down[key] = 1;
        contact(i, -1, V(0, 1, 0), d, b[i].v);
      } else
        down[key] = 0;
      for (int j = i + 1; j < NB; j++) {
        V q = b[i].p - b[j].p;
        F l = len(q);
        if (l < 2 * R) {
          if (j == 5 && tHit == 0) tHit = n * dt;
          contact(i, j, q / l, (2 * R - l) / 2, b[i].v - b[j].v);
        }
      }
    }
    for (int i = 0; i < NB; i++) {
      bool rest = i < 5 && tHit == 0;
      if (rest) continue;
      b[i].v += f[i] * (dt / m);
      b[i].p += b[i].v * dt;
      b[i].w += tq[i] * (dt / I);
      F w = len(b[i].w);
      if (w > 1e-5f) b[i].q = qaxis(b[i].w, w * dt) * b[i].q;
      if (worst[i] > 0) b[i].ax = wa[i];
      F target = 1 - .62f * worst[i] / R;
      b[i].s = target;
    }
    if (n % each == 0)
      for (int i = 0; i < NB; i++)
        rec.push_back(b[i]);
  }
  recN = int(rec.size()) / NB;
}
static void simAt(F t, std::vector<Ball> &o) {
  F x = clampf(t / REC, 0, recN - 2.f);
  int i = int(x);
  F a = x - i;
  for (int k = 0; k < NB; k++) {
    const Body &p = rec[i * NB + k], &q = rec[(i + 1) * NB + k];
    Ball A, B;
    A.p = p.p;
    A.q = p.q;
    A.ax = p.ax;
    A.s = p.s;
    A.red = p.red;
    B = A;
    B.p = q.p;
    B.q = q.q;
    B.ax = q.ax;
    B.s = q.s;
    o.push_back(lerpBall(A, B, a));
  }
}

// screen time -> simulated time for the hit: approach, near-freeze at contact, then release
static F hitTime(F t) {
  static std::vector<F> tab;
  if (tab.empty()) {
    F s = 0;
    const F d = 1e-3f;
    F pre = 0;
    for (F u = 0; u < 4; u += d) {
      F v = mix(mix(.25f, .030f, smooth(.36f, .56f, u)), .30f, smooth(.86f, 1.9f, u));
      tab.push_back(s);
      s += v * d;
    }
    pre = tab[600];
    for (auto &v : tab)
      v += tHit - pre;
  }
  F x = clampf(t * 1000, 0, tab.size() - 2.f);
  int i = int(x);
  return mix(tab[i], tab[i + 1], x - i);
}

static void shotA(F t, State &s) {  // lights come up over the six balls on the centre line
  for (int i = 0; i < 6; i++) {
    Ball b;
    b.p = V(0, R, rowZ(i));
    b.q = i == 5 ? faceq(.42f, -.18f, -.12f) : rowQ(i);
    b.red = i == 5;
    s.balls.push_back(b);
  }
  F on[4] = {.12f, .62f, .98f, 1.28f};
  for (int i = 0; i < 4; i++)
    s.lit[i] = strike(t - on[i]);
  F k = ease(t / 4.2f);
  s.cam.o = V(mix(.52f, .30f, k) + wob(t, 1) * .006f, mix(.15f, .125f, k) + wob(t, 2) * .004f, mix(2.55f, 2.05f, k));
  s.cam.t = V(mix(-.02f, -.05f, k), mix(.13f, .115f, k), 0);
  s.cam.fov = 37;
  s.cam.ap = .011f;
  s.cam.foc = len(s.cam.o - V(0, R, rowZ(5))) - R * .6f;
  s.expo = 1.7f;
}

static void shotB(F t, State &s) {  // with the ball, towards the painted wall
  const F slow = .30f;
  F u = t * slow;
  Ball r;
  r.p = V(-9.2f + 13.5f * u, 1.25f + 1.5f * u - 4.905f * u * u * .55f, .15f - .25f * u);
  r.q = qaxis(V(.25f, .3f, -1), u * 30 + .5f) * faceq(-1.45f, .1f, .2f);
  r.red = 1;
  s.balls.push_back(r);
  F st[4][4] = {{3.4f, 1.42f, .62f, 11}, {8.6f, .95f, -.95f, 12}, {3.1f, 2.05f, -1.9f, 10}, {12.f, 1.7f, 1.6f, 13}};
  for (int i = 0; i < 4; i++) {
    Ball y;
    y.p = V(st[i][0] - st[i][3] * u, st[i][1] + 1.2f * u - 4.905f * u * u, st[i][2]);
    y.q = qaxis(V(.2f, .5f, 1), u * 26 + i) * rndq(i);
    s.balls.push_back(y);
  }
  F lag = mix(-.98f, -1.16f, ease(t / 2.5f));
  s.cam.o = r.p + V(lag, .06f + wob(t, 4) * .03f, .27f + wob(t, 5) * .04f);
  s.cam.t = s.cam.o + V(1.3f, .085f, -.02f);
  s.cam.fov = 50;
  s.cam.ap = .012f;
  s.cam.foc = len(s.cam.o - r.p);
  s.cam.up = V(0, 1, .055f + wob(t, 6) * .05f);
  s.expo = 1.5f;
}

static void shotC(F t, State &s) {  // contact
  F u = hitTime(t);
  simAt(u, s.balls);
  F k = ease(t / 2.8f);
  s.cam.o = V(mix(.98f, .86f, k) + wob(t, 7) * .008f, mix(.15f, .18f, k), mix(1.98f, 1.84f, k));
  s.cam.t = V(mix(-.10f, .02f, k), mix(.10f, .15f, k), rowZ(4) - .10f);
  s.cam.fov = 36;
  s.cam.ap = .012f;
  s.cam.foc = len(s.cam.o - V(-.10f, .1f, rowZ(4) + .02f));
  s.expo = 1.65f;
  F a = u - tHit;
  if (a > 0)
    for (int i = 0; i < 90; i++) {
      F th = h3(i, 1, 9) * 6.283f, sp = .5f + 2.6f * h3(i, 2, 9), up = .6f + 2.4f * h3(i, 3, 9) * h3(i, 4, 9);
      F dr = (1 - std::exp(-a * 9)) / 9;
      Speck k2;
      k2.p = V(-.05f + (std::cos(th) * sp + 1.0f) * dr, .11f + (up - 1.1f) * dr - 1.5f * a * a,
               rowZ(4) + .07f + (std::sin(th) * sp - 1.0f) * dr);
      if (k2.p.y < .002f) k2.p.y = .002f;
      k2.r = .0006f + .0013f * h3(i, 5, 9);
      s.dust.push_back(k2);
    }
}

static F slot(int i) {
  return (i - 2.5f) * .8f;
}
static void shotD(F t, State &s) {  // from above: the balls come back to the line, the club's name on the floor
  F from[5][4] = {{2.5f, -3.9f, 0, 1.75f},
                  {-3.1f, -2.6f, .05f, 2.05f},
                  {3.0f, .7f, 0, 2.2f},
                  {-2.9f, 1.4f, .15f, 2.4f},
                  {2.2f, 4.1f, 0, 1.95f}};
  for (int i = 0; i < 5; i++) {
    F x = clampf((t - from[i][2]) / from[i][3], 0, 1), e = 1 - (1 - x) * (1 - x);
    V a(from[i][0], R, from[i][1]), b(0, R, slot(i)), d = b - a;
    F L = len(d);
    Ball q;
    q.p = a + d * e;
    q.q = qaxis(cross(V(0, 1, 0), d), -L * (1 - e) / R) * faceq(PI / 2, 0, 0) *
          qaxis(V(0, 1, 0), (h3(i, 8, 8) - .5f) * .7f);
    q.q = qaxis(cross(V(0, 1, 0), d), -L * (1 - e) / R) * qaxis(V(0, 0, 1), -.95f) *
          faceq(PI / 2 + (h3(i, 8, 8) - .5f) * .8f, 0, 0);
    s.balls.push_back(q);
  }
  {
    F u = t - 1.40f, y = 9;
    F g = 9.81f, h0 = 5.15f, t1 = std::sqrt(2 * (h0 - R) / g), v1 = 2.9f, t2 = 2 * v1 / g, v2 = 1.25f, t3 = 2 * v2 / g,
      sq = 1;
    if (u < t1)
      y = h0 - g / 2 * u * u;
    else if (u < t1 + t2) {
      F w = u - t1;
      y = R + v1 * w - g / 2 * w * w;
    } else if (u < t1 + t2 + t3) {
      F w = u - t1 - t2;
      y = R + v2 * w - g / 2 * w * w;
    } else
      y = R;
    for (F c : {t1, t1 + t2}) {
      F w = std::fabs(u - c) / .035f;
      if (w < 1) sq = std::min(sq, 1 - (c == t1 ? .3f : .12f) * (1 - w * w));
    }
    Ball q;
    q.red = 1;
    F z = u < t1        ? mix(.16f, 1.72f, u / t1)
          : u < t1 + t2 ? mix(1.72f, 1.95f, (u - t1) / t2)
                        : mix(1.95f, 2.f, clampf((u - t1 - t2) / t3, 0, 1));
    q.p = V(u < t1 ? mix(.12f, 0, u / t1) : 0, y, z);
    if (y < R * 1.3f && sq < 1) q.p.y = R * sq;
    q.s = sq;
    F left = std::max(0.f, t1 + t2 + t3 - u);
    q.q = qaxis(V(.4f, .2f, 1), -left * 5.5f) * qaxis(V(0, 0, 1), -.95f) * faceq(PI / 2 + .1f, 0, 0);
    if (u >= 0) s.balls.push_back(q);
  }
  F off[4] = {4.50f, 4.86f, 5.04f, 4.68f};
  for (int i = 0; i < 4; i++)
    s.lit[i] = t < off[i] ? 1.f : std::exp(-(t - off[i]) * 26);
  F k = ease(t / 3.4f);
  F r = mix(.16f, 0.f, k);
  s.cam.o = V(0, 5.72f, 0);
  s.cam.t = V(.02f, 0, 0);
  s.cam.up = V(std::cos(r), 0, std::sin(r));
  s.cam.fov = mix(65, 57.5f, k);
  s.cam.ap = .012f;
  s.cam.foc = 5.72f - .06f;
  s.cam.o = V(.02f, 5.72f, 0);
  s.expo = 1.95f;
}

static void at(F f, State &s) {
  F t = f / FPS;
  if (f < SB)
    shotA(t, s);
  else if (f < SC)
    shotB(t - SB / FPS, s);
  else if (f < SD)
    shotC(t - SC / FPS, s);
  else
    shotD(t - SD / FPS, s);
}
static void frame(int f, State &A, State &B) {
  at(f, A);
  int e = f < SB ? SB : f < SC ? SC : f < SD ? SD : END;
  at(std::min(f + SHUTTER, e - .01f), B);
  if (B.balls.size() != A.balls.size()) B.balls = A.balls;
  if (B.dust.size() != A.dust.size()) B.dust = A.dust;
}
static void night(State &s) {  // still for the contact section: the row waits in a dark hall
  for (int i = 0; i < 6; i++) {
    Ball b;
    b.p = V(0, R, (2.5f - i) * .46f + .1f);
    b.q = i == 0 ? faceq(PI / 2 - .15f, -.12f, .1f) : qaxis(V(0, 1, 0), PI / 2) * rowQ(i);
    b.red = i == 0;
    s.balls.push_back(b);
  }
  s.lit[0] = .25f;
  s.lit[1] = .85f;
  s.lit[2] = 1.f;
  s.lit[3] = .25f;
  s.art = false;
  s.cam.o = V(3.1f, .42f, .15f);
  s.cam.t = V(0, .60f, .15f);
  s.cam.fov = 50;
  s.cam.ap = .008f;
  s.cam.foc = 3.0f;
  s.expo = 1.55f;
}
static F still(const std::string &n, State &A, State &B) {
  if (n == "night") {
    night(A);
    B = A;
    return A.expo;
  }
  if (n == "line") {
    shotA(3.6f, A);
    A.cam.fov = 40;
  } else if (n == "lockup") {
    shotD(4.4f, A);
  } else {
    at(F(atof(n.c_str())), A);
  }
  B = A;
  return A.expo;
}
static void cues(const std::string &f) {
  std::ofstream o(f);
  o << "floor " << tFloor << "\nhit " << tHit << "\nshots " << SB / FPS << " " << SC / FPS << " " << SD / FPS << " "
    << END / FPS << "\n";
  std::vector<F> scr;
  for (F h : hits) {
    for (F u = 0; u < (SD - SC) / FPS; u += .002f)
      if (hitTime(u) >= h) {
        o << "contact " << SC / FPS + u << "\n";
        break;
      }
  }
  for (F u = 0; u < 3; u += .002f)
    if (hitTime(u) >= tHit) {
      o << "smash " << SC / FPS + u << "\n";
      break;
    }
}
