// M5Stack / ESP32 / ESP32-C3 / ESP32-S3 I/O layer for IJM5Stack (BASIC 1.4 compatible)
#ifndef __ICHIGOJAM_IO_H__
#define __ICHIGOJAM_IO_H__

#ifdef __cplusplus
extern "C" {
#endif

void ij_io_init(void);
void ij_led_set(int st);
int ij_btn_get(void);
int ij_btn_physical_get(void);
void ij_out_set(int port, int st);
int ij_in_get(void);
int ij_ana_get(int n);
void ij_pwm_set(int port, int plen, int len);
int ij_i2c_xfer(uint8_t writemode, uint16_t* param, uint8_t* ram_area, int offset_ramrom, int ram_size);

#ifdef __cplusplus
}
#endif

/*S_INLINE*/ void IJB_pwm(int port, int plen, int len);
S_INLINE void pwm_off(int port);
void io_init();
S_INLINE void io_set(int n);
S_INLINE int analog_get(int ch);
S_INLINE int io_get();
S_INLINE void IJB_led(int st);
/*S_INLINE*/ int IJB_in();
S_INLINE void IJB_clo();
S_INLINE int IJB_ana(int n);
/*S_INLINE*/ int IJB_btn(int n);
/*S_INLINE*/ void IJB_out(int port, int st);
S_INLINE int IJB_i2c(uint8 writemode, uint16* param);

int i2c0_init() {
  return 0;
}

/*S_INLINE*/ void IJB_pwm(int port, int plen, int len) {
  ij_pwm_set(port, plen, len);
}
S_INLINE void pwm_off(int port) {
  ij_pwm_set(port, 0, 0);
}
void io_init() {
  ij_io_init();
}
S_INLINE int analog_get(int ch) {
  return ij_ana_get(ch);
}

#define ANA_THRESHOLD (1024 / 4)
S_INLINE int io_get() {
  return ij_in_get();
}
S_INLINE void io_set(int n) {
  ij_out_set(0, n);
}

S_INLINE void IJB_led(int st) {
  ij_led_set(st);
}
/*S_INLINE*/ int IJB_in() {
  return ij_in_get();
}
/*S_INLINE*/ void IJB_out(int port, int st) {
  ij_out_set(port, st);
}
/*S_INLINE*/ int IJB_btn(int n) {
  (void)n;
  return ij_btn_get();
}
S_INLINE int IJB_ana(int n) {
  return ij_ana_get(n);
}
S_INLINE void IJB_clo() {
  ij_io_init();
}

S_INLINE int IJB_i2c(uint8 writemode, uint16* param) {
  return ij_i2c_xfer(writemode, param, RAM_AREA, OFFSET_RAMROM, SIZE_RAM);
}

#endif
