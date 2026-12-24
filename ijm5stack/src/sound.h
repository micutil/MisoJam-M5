#ifndef __SOUND_H__
#define __SOUND_H__

#ifdef __cplusplus
extern "C" {
#endif

void ij_sound_init(void);
void ij_sound_tone(int period_us);
void ij_sound_switch(int on);

#ifdef __cplusplus
}
#endif

INLINE void sound_init(void) {
  ij_sound_init();
}

S_INLINE void sound_tone(int t) {
  ij_sound_tone(t);
}

static void sound_switch(int on) {
  ij_sound_switch(on);
}

S_INLINE void sound_tick(void) {
}

#endif
