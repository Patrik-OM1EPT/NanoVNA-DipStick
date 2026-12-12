/*
 * DipStick for the LiteVNA 64: what the jog means.
 *
 * The LiteVNA's jog has left, right and a push, but the push is not wired to any pin the
 * firmware can read (AetherVNA's probe found nothing on it). So DipStick's "push to open,
 * hold the push to go back" becomes:
 *   click left / right    move (one step each click, when it is let go)
 *   hold right            open (DipStick's push)
 *   hold left             back (DipStick's long push)
 * Holding no longer repeats the move: hold means open or back.
 *
 * Plain C with no hardware, so `make -C LITEVNA_64 test` can check it on a PC.
 * GPL v3 or later, like DipStick.
 */
#pragma once
#include <stdint.h>

#define JOG_HOLD_MS     450     /* held this long: open (right) or back (left) */
#define JOG_DEBOUNCE_MS 30      /* a press this soon after letting go is contact bounce */

enum { JOG_EV_NONE, JOG_EV_PREV, JOG_EV_NEXT, JOG_EV_OPEN, JOG_EV_BACK };

typedef struct {
  uint8_t held;                 /* JOG_L or JOG_R while a press is being followed, else 0 */
  uint8_t fired;                /* the hold has already acted */
  uint32_t t_down, t_up;
} jog_state_t;

/* raw: JOG_L / JOG_R bits held now (from hw.h; 1 and 2). Call it often (every few ms to tens
   of ms); it returns at most one event per call. */
static inline int jog_step(jog_state_t *j, int raw, uint32_t now) {
  if (!j->held) {
    if (!raw || now - j->t_up < JOG_DEBOUNCE_MS) return JOG_EV_NONE;
    j->held = (raw & 2) ? 2 : 1;                /* both at once: right wins */
    j->t_down = now; j->fired = 0;
    return JOG_EV_NONE;
  }
  if (!(raw & j->held)) {                       /* let go */
    int ev = j->fired ? JOG_EV_NONE : j->held == 2 ? JOG_EV_NEXT : JOG_EV_PREV;
    j->held = 0; j->t_up = now;
    return ev;
  }
  if (!j->fired && now - j->t_down >= JOG_HOLD_MS) {
    j->fired = 1;
    return j->held == 2 ? JOG_EV_OPEN : JOG_EV_BACK;
  }
  return JOG_EV_NONE;
}

/* Would jog_step have something to do now? (So a sweep only stops for the jog when it must.) */
static inline int jog_pending(const jog_state_t *j, int raw, uint32_t now) {
  if (!j->held) return raw && now - j->t_up >= JOG_DEBOUNCE_MS;
  if (!(raw & j->held)) return 1;
  return !j->fired && now - j->t_down >= JOG_HOLD_MS;
}
