/*
 * PC test of the LiteVNA 64 jog gestures (jog.h): `make -C LITEVNA_64 test`.
 * GPL v3 or later, like DipStick.
 */
#include <stdio.h>
#include "jog.h"

static jog_state_t j;
static uint32_t t;
static int fails;

/* Hold `raw` for ms milliseconds, polling every 5 ms; returns the events seen, in order */
static int run(int raw, int ms, int *ev, int max) {
  int n = 0;
  for (int k = 0; k < ms; k += 5, t += 5) {
    int e = jog_step(&j, raw, t);
    if (e && n < max) ev[n++] = e;
  }
  return n;
}
static void expect(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }

int main(void) {
  int ev[8], n;
  t = 1000;
  run(0, 100, ev, 8);
  n = run(2, 120, ev, 8); expect("a click right does nothing while held", n == 0);
  n = run(0, 50, ev, 8);  expect("...and steps NEXT when let go", n == 1 && ev[0] == JOG_EV_NEXT);
  n = run(1, 120, ev, 8); n += run(0, 50, ev + n, 8 - n);
  expect("a click left steps PREV", n == 1 && ev[0] == JOG_EV_PREV);
  n = run(2, 1500, ev, 8); expect("holding right opens, once", n == 1 && ev[0] == JOG_EV_OPEN);
  n = run(0, 50, ev, 8);  expect("...and letting go after it does not step", n == 0);
  n = run(1, 600, ev, 8); n += run(0, 50, ev + n, 8 - n);
  expect("holding left goes back, once", n == 1 && ev[0] == JOG_EV_BACK);
  n = run(2, JOG_HOLD_MS - 20, ev, 8); n += run(0, 50, ev + n, 8 - n);
  expect("just short of the hold time is still a click", n == 1 && ev[0] == JOG_EV_NEXT);
  /* bounce: let go, touch again within the debounce time, let go */
  n = run(2, 100, ev, 8); n += run(0, 10, ev + n, 8 - n); n += run(2, 10, ev + n, 8 - n); n += run(0, 60, ev + n, 8 - n);
  expect("contact bounce on release is one click", n == 1 && ev[0] == JOG_EV_NEXT);
  n = run(3, 100, ev, 8); n += run(0, 50, ev + n, 8 - n);
  expect("both at once count as right", n == 1 && ev[0] == JOG_EV_NEXT);
  n = run(2, 100, ev, 8); n += run(3, 100, ev + n, 8 - n); n += run(1, 100, ev + n, 8 - n);
  expect("rocking from right to left: right ends when it lets go", n >= 1 && ev[0] == JOG_EV_NEXT);
  run(0, 100, ev, 8);
  {
    jog_state_t s = {0};
    expect("nothing pending at rest", !jog_pending(&s, 0, 5000));
    expect("a press is pending", jog_pending(&s, 2, 5000));
    jog_step(&s, 2, 5000);
    expect("a fresh hold is not pending", !jog_pending(&s, 2, 5100));
    expect("...until the hold time", jog_pending(&s, 2, 5000 + JOG_HOLD_MS));
    expect("letting go is pending", jog_pending(&s, 0, 5100));
  }
  printf("\n%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
