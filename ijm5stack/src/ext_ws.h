#ifndef __EXT_WS_H__
#define __EXT_WS_H__

#ifdef __cplusplus
extern "C" {
#endif

void ij_ws_led(int nled, int repeat, const int16_t* arr, int max_len);

#ifdef __cplusplus
}
#endif

S_INLINE void ws_out(int port, int nled, int repeat) {
  (void)port;
  ij_ws_led(nled, repeat, var, IJB_SIZEOF_ARRAY + IJB_SIZEOF_VAR);
}

#endif
