#ifndef __FLASHSTORAGE_H__
#define __FLASHSTORAGE_H__

static inline void flash_init(void) {}

INLINE int IJB_file(void) {
  return _g.lastfile;
}

int IJB_save(int n, uint8* list, int size) {
  if (n < 0 || n > 19) return -1;
  int r = ij_nvs_save(n, list, size);
  if (r == 0) _g.lastfile = n;
  return r;
}

int IJB_load(int n, uint8* list, int sizelimit, int init) {
  if (n < 0 || n > 19) return -1;
  if (init) _g.lastfile = n;
  int sz = ij_nvs_load(n, list, sizelimit);
  if (sz < 0) return -1;
  for (int i = sz; i < sizelimit; i++) list[i] = 0;
  if (init) {
    for (int i = sz - 1; i >= 0 && list[i]; i--, sz--) list[i] = 0;
  }
  return sz;
}

#endif
