// Copyright 2014-2026 the IchigoJam authors. All rights reserved. MIT license.
#ifndef __CONFIG_H__
#define __CONFIG_H__

#define NO_MEMCPY
#include <string.h>
#include "ichigojam-stddef.h"
#include <stdint.h>

#define PSG_TICK_FREQ 60
#define PSG_TICK_PER_SEC 60
#define PSG_TRUE_TONE

#include "ij_version.h"

#ifndef IJ_4K_MODE
#define IJ_4K_MODE 0
#endif
#ifndef IJ_EXT_ILI9341
#define IJ_EXT_ILI9341 0
#endif

#if IJ_4K_MODE && IJ_EXT_ILI9341
#define IJB_VER_STR IJM5_VER_NUM 4K/LCD
#elif IJ_4K_MODE
#define IJB_VER_STR IJM5_VER_NUM 4K
#elif IJ_EXT_ILI9341
#define IJB_VER_STR IJM5_VER_NUM LCD
#else
#define IJB_VER_STR IJM5_VER_NUM
#endif
#if defined(IJ_BOARD_GENERIC_ESP32)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (ESP32)\n"
#elif defined(IJ_BOARD_GENERIC_ESP32C3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (ESP32-C3)\n"
#elif defined(IJ_BOARD_GENERIC_ESP32S3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (ESP32-S3)\n"
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StampC3U)\n"
#else
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StampC3)\n"
#endif
#elif defined(IJ_BOARD_CARDPUTER_ADV)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (CardputerAdv)\n"
#elif defined(IJ_BOARD_CARDPUTER) || defined(ARDUINO_m5stack_cardputer)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (Cardputer)\n"
#elif defined(IJ_BOARD_STICK_S3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StickS3)\n"
#elif defined(ARDUINO_m5stack_stamp_s3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StampS3)\n"
#elif defined(ARDUINO_m5stack_stamp_pico)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StampPico)\n"
#elif defined(ARDUINO_m5stack_atoms3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (AtomS3)\n"
#elif defined(IJ_BOARD_STICKC_PLUS2) || defined(ARDUINO_m5stack_stickc_plus2)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StickC+2)\n"
#elif defined(ARDUINO_m5stack_stickc_plus)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StickC+)\n"
#elif defined(IJ_BOARD_STICKC) || defined(ARDUINO_micono_stickc) || defined(ARDUINO_m5stack_stickc)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (StickC)\n"
#elif defined(IJ_BOARD_CORES3) || defined(ARDUINO_m5stack_cores3)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (CoreS3)\n"
#elif defined(IJ_BOARD_CORE2) || defined(ARDUINO_m5stack_core2)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (Core2)\n"
#elif defined(ARDUINO_m5stack_core)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (Core)\n"
#elif defined(IJ_BOARD_ATOM_ECHO)
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (AtomEcho)\n"
#else
#define IJB_TITLE "MisoJam M5 " STRING2(IJB_VER_STR) " (Atom)\n"
#endif

#define VER_PLATFORM PLATFORM_CONSOLE
#define USE_EXTENSION

#endif // __CONFIG_H__
