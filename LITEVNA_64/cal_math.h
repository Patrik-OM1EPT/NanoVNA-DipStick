/*
 * DipStick for the LiteVNA 64: the error correction, one point at a time. Used by the
 * sweep (dipstick.c), the USB shell (shell.c) and checked against a full two-port error
 * model by cal_test.c (make test).
 *
 * Port 1 (S11): the one-port model, directivity Ed, source match Es, reflection tracking Er
 * (from OPEN, SHORT and LOAD):          S11a = (S11m - Ed) / (Er + Es (S11m - Ed))
 *
 * Port 2 (S21): enhanced response, as AetherVNA does it (fw/vna.c there). A THRU measures
 * the transmission tracking Et together with port 2's match as port 1 sees it (g, the
 * corrected S11 with the THRU on), so the mismatch between port 1 and the part comes out:
 *   THRU:  Et = S21m_thru (1 - Es g)          part:  S21a = S21m / Et (1 - Es S11a)
 * Not corrected: leakage between the ports (no isolation step), and port 2's own match
 * against a part that is not matched on its output side (what full two-port needs).
 *
 * GPL v3 or later, like DipStick.
 */
#pragma once

static inline void cm_mul(const float a[2], const float b[2], float o[2]) {
  float r = a[0] * b[0] - a[1] * b[1], i = a[0] * b[1] + a[1] * b[0];
  o[0] = r; o[1] = i;
}
static inline void cm_div(const float a[2], const float b[2], float o[2]) {
  float d = b[0] * b[0] + b[1] * b[1];
  if (d <= 0) { o[0] = o[1] = 0; return; }
  float r = (a[0] * b[0] + a[1] * b[1]) / d, i = (a[1] * b[0] - a[0] * b[1]) / d;
  o[0] = r; o[1] = i;
}

// c: Ed, Es, Er (ETERM_ED, ETERM_ES, ETERM_ER)
static void apply_error_term(float d[2], float c[][2]) {
  float mr = d[0] - c[0][0], mi = d[1] - c[0][1];
  float er = c[2][0] + mr * c[1][0] - mi * c[1][1];
  float ei = c[2][1] + mr * c[1][1] + mi * c[1][0];
  float sq = er * er + ei * ei;
  if (sq <= 0) return;
  d[0] = (mr * er + mi * ei) / sq;
  d[1] = (mi * er - mr * ei) / sq;
}

// 1 - Es g
static inline void cm_one_minus(const float es[2], const float g[2], float o[2]) {
  float p[2]; cm_mul(es, g, p);
  o[0] = 1 - p[0]; o[1] = -p[1];
}
// From the THRU: raw S21 t21, and g its corrected S11 (port 2's match through the THRU)
static void s21_et_from_thru(const float t21[2], const float g[2], const float es[2], float et[2]) {
  float k[2]; cm_one_minus(es, g, k);
  cm_mul(t21, k, et);
}
// A part: raw S21 to corrected, with its corrected S11
static void apply_s21(float s21[2], const float s11a[2], const float es[2], const float et[2]) {
  float q[2], k[2];
  cm_div(s21, et, q);
  cm_one_minus(es, s11a, k);
  cm_mul(q, k, s21);
}
