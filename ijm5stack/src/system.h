#ifndef __SYSTEM_H__
#define __SYSTEM_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void ij_delay_ms(uint32_t ms);
int ij_tick_16ms(void);
void ij_poll_serial(void);
void ij_serial_write_byte(uint8_t b);
void ij_serial_write_bytes(const uint8_t* buf, int len);
int ij_serial_read_byte(void);
int ij_nvs_save(int n, const uint8_t* list, int size);
int ij_nvs_load(int n, uint8_t* list, int max_size);
int ij_get_sleep_flag(void);

#ifdef __cplusplus
}
#endif

static inline int getSleepFlag(void) { return ij_get_sleep_flag(); }
static inline void system_init(void) {
  _g.uartmode_txd = 6;
  _g.psgratio = 1;
  _g.psgtempo = 120;
}
static inline void enterDeepSleep(int waitsec) { (void)waitsec; }
INLINE void deepPowerDown(void) {}
INLINE void IJB_sleep(void) {}
S_INLINE void IJB_reset(void) {}

int IJB_wait(int n, int active) {
  (void)active;
  for (int i = 0; i < n; i++) {
    ij_poll_serial();
    if (ij_tick_16ms()) {
      psg_tick();
    }
    if (_g.key_flg_esc) {
      return 1;
    }
    ij_delay_ms(16);
  }
  return 0;
}

#endif
