/*
 * Host test for cal_math.h (make test). A one-path VNA (the stimulus only leaves port 1)
 * with random error terms measures random parts through the full model:
 *   e00 directivity, e11 source match, e10e01 reflection tracking,
 *   e10e32 transmission tracking, e22 port 2's match, e30 leakage (0 here, as assumed)
 *   S11m = e00 + e10e01 S11' / (1 - e11 S11'),  S11' = S11 + S21 S12 e22 / (1 - S22 e22)
 *   S21m = e10e32 S21 / ((1 - e11 S11)(1 - e22 S22) - e11 e22 S21 S12)
 * The calibration solves Ed, Es, Er from ideal OPEN, SHORT and LOAD (as dipstick.c does) and
 * Et from a THRU. Enhanced response is exact for a part matched on its output side (S22 = 0)
 * or a perfect port 2 (e22 = 0); for anything else the test shows what is left.
 *
 * GPL v3 or later, like DipStick.
 */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "cal_math.h"

typedef double complex cx;
static int fails;
#define CHECK(c, ...) do { printf("  %s  ", (c) ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!(c)) fails++; } while (0)

static double rnd(double a) { return a * (2.0 * rand() / RAND_MAX - 1); }
static cx rc(double a) { return rnd(a) + I * rnd(a); }
static cx polar(double m, double ph) { return m * cexp(I * ph); }

typedef struct { cx e00, e11, e10e01, e10e32, e22; } box_t;
typedef struct { cx s11, s21, s12, s22; } part_t;

static void measure(const box_t *b, const part_t *p, cx *s11m, cx *s21m) {
  cx s11p = p->s11 + p->s21 * p->s12 * b->e22 / (1 - p->s22 * b->e22);
  *s11m = b->e00 + b->e10e01 * s11p / (1 - b->e11 * s11p);
  *s21m = b->e10e32 * p->s21 / ((1 - b->e11 * p->s11) * (1 - b->e22 * p->s22) - b->e11 * b->e22 * p->s21 * p->s12);
}
static void tof(cx z, float o[2]) { o[0] = (float)creal(z); o[1] = (float)cimag(z); }
static cx toc(const float v[2]) { return v[0] + I * v[1]; }

// One-port solve from ideal OPEN (+1), SHORT (-1), LOAD (0): Ed = load, and from
// m = Ed + Er G / (1 - Es G):  Es = (o + s - 2 Ed) / (o - s),  Er = (o - Ed)(1 - Es)
static void solve(const box_t *b, float c[4][2]) {
  part_t open = {1, 0, 0, 0}, shrt = {-1, 0, 0, 0}, load = {0, 0, 0, 0}, thru = {0, 1, 1, 0};
  cx o, s, l, t21, t11, x;
  measure(b, &open, &o, &x); measure(b, &shrt, &s, &x); measure(b, &load, &l, &x);
  cx ed = l, es = (o + s - 2 * ed) / (o - s), er = (o - ed) * (1 - es);
  tof(ed, c[0]); tof(es, c[1]); tof(er, c[2]);
  measure(b, &thru, &t11, &t21);
  float g[2]; tof(t11, g); apply_error_term(g, c);                    // the THRU's corrected S11
  float t[2]; tof(t21, t);
  s21_et_from_thru(t, g, c[1], c[3]);
}
static void correct(const box_t *b, const part_t *p, float c[4][2], cx *s11, cx *s21) {
  cx m11, m21; measure(b, p, &m11, &m21);
  float d[2], e[2]; tof(m11, d); tof(m21, e);
  apply_error_term(d, c);
  apply_s21(e, d, c[1], c[3]);
  *s11 = toc(d); *s21 = toc(e);
}
static double db(cx z) { return 20 * log10(cabs(z)); }

int main(void) {
  srand(7);
  printf("Error correction (cal_math.h) against a full one-path model:\n");
  double worst11 = 0, worst21 = 0, worst21_e22 = 0, worst_loss = 0;
  for (int k = 0; k < 2000; k++) {
    // a plausible front end: directivity -20 dB or so, match -15 dB, tracking 0.05 to 1 at any phase
    box_t b = {rc(0.1), rc(0.18), polar(0.05 + 0.95 * fabs(rnd(1)), rnd(M_PI)),
               polar(0.05 + 0.95 * fabs(rnd(1)), rnd(M_PI)), rc(0.18)};
    float c[4][2]; solve(&b, c);
    // a part matched on its output (an attenuator into a matched load, a filter's pass band...)
    part_t p = {rc(0.6), polar(0.01 + 0.99 * fabs(rnd(1)), rnd(M_PI)), 0, 0};
    p.s12 = p.s21;
    cx a11, a21; correct(&b, &p, c, &a11, &a21);
    // S11 corrected is what the part shows with port 2 on it: S11 + S21 S12 e22 (here S22 = 0)
    cx want11 = p.s11 + p.s21 * p.s12 * b.e22;
    double e11 = cabs(a11 - want11), e21 = cabs(a21 / p.s21 - 1);
    if (e11 > worst11) worst11 = e11;
    if (e21 > worst21) worst21 = e21;
    // any part, port 2 perfectly matched
    box_t b0 = b; b0.e22 = 0; solve(&b0, c);
    part_t q = {rc(0.6), polar(0.01 + 0.99 * fabs(rnd(1)), rnd(M_PI)), 0, rc(0.6)};
    q.s12 = q.s21;
    correct(&b0, &q, c, &a11, &a21);
    double e2 = cabs(a21 / q.s21 - 1);
    if (e2 > worst21_e22) worst21_e22 = e2;
    // the leftover with both mismatched: port 2 at -20 dB, a part with S22 -10 dB
    box_t b2 = b; b2.e22 = polar(0.1, rnd(M_PI)); solve(&b2, c);
    part_t m = {rc(0.3), polar(0.5, rnd(M_PI)), 0, polar(0.316, rnd(M_PI))};
    m.s12 = m.s21;
    correct(&b2, &m, c, &a11, &a21);
    double el = fabs(db(a21) - db(m.s21));
    if (el > worst_loss) worst_loss = el;
  }
  CHECK(worst11 < 1e-4, "S11 after OPEN, SHORT, LOAD: exact, 2000 random front ends and parts (worst %.1e)", worst11);
  CHECK(worst21 < 1e-4, "S21 after a THRU, part matched on its output: exact, any port 2 match (worst %.1e)", worst21);
  CHECK(worst21_e22 < 1e-4, "S21 with port 2 perfectly matched: exact for any part (worst %.1e)", worst21_e22);
  // the leftover is port 2's mismatch against the part's output: at most 1 / (1 - |e22| |S22|)
  double lim = 20 * log10(1 / (1 - 0.1 * 0.316));
  CHECK(worst_loss <= lim + 0.01, "port 2 at -20 dB and a part's output at -10 dB: off by up to %.3f dB, the %.3f dB mismatch limit (what enhanced response leaves)", worst_loss, lim);

  // The THRU itself, and a part through the uncorrected ratio
  {
    box_t b = {0.05, 0.12 + 0.05 * I, 0.7 * cexp(-I * 1.0), 0.6 * cexp(-I * 2.0), 0.1 * I};
    float c[4][2]; solve(&b, c);
    part_t thru = {0, 1, 1, 0}, att = {0, 0.316227766, 0.316227766, 0};
    cx a11, a21; correct(&b, &thru, c, &a11, &a21);
    CHECK(fabs(db(a21)) < 1e-4 && fabs(carg(a21)) < 1e-4, "the THRU reads 0.000 dB and 0 degrees after its own calibration (%.5f dB)", db(a21));
    correct(&b, &att, c, &a11, &a21);
    CHECK(fabs(db(a21) + 10) < 1e-3, "a matched 10 dB attenuator reads %.3f dB", db(a21));
    // without the source match term, the THRU's mismatch would show
    cx m11, m21, t11, t21; measure(&b, &att, &m11, &m21); measure(&b, &thru, &t11, &t21);
    double raw = db(m21 / t21);
    CHECK(fabs(raw + 10) > 1e-3, "...where dividing by the THRU alone is off by %.4f dB here (the term is needed)", fabs(raw + 10));
  }

  printf("\n%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
