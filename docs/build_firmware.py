#!/usr/bin/env python3
import json
import os
import subprocess
import sys

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SKETCH_DIR = os.path.join(REPO_ROOT, "ijm5stack")
DOCS_DIR = os.path.join(REPO_ROOT, "docs")
FW_DIR = os.path.join(DOCS_DIR, "firmware")
MANIFEST_DIR = os.path.join(DOCS_DIR, "manifests")

BOOT_APP0 = "/Users/micono/Library/Arduino15/packages/m5stack/hardware/esp32/2.0.9/tools/partitions/boot_app0.bin"

INC_FLAGS = (
    f"-DC99 "
    f"-I{os.path.join(SKETCH_DIR, 'src')} "
    f"-I{os.path.join(REPO_ROOT, 'IchigoJam_BASIC')} "
    f"-I{os.path.join(REPO_ROOT, 'console', 'src')}"
)

VARIANTS = [
    # M5Stack Core (ESP32) - 4 variants
    {
        "id": "m5stack_core_1k",
        "board": "M5Stack Core",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core:PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stack Core",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stack_core_1k_ili9341",
        "board": "M5Stack Core",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core:PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stack Core",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stack_core_4k",
        "board": "M5Stack Core",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stack Core",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stack_core_4k_ili9341",
        "board": "M5Stack Core",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stack Core",
        "version": "1.0.1-4K-LCD",
    },
    # M5StampS3 (ESP32-S3) - 4 variants
    {
        "id": "m5stamp_s3_1k",
        "board": "M5StampS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5StampS3",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stamp_s3_1k_ili9341",
        "board": "M5StampS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5StampS3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stamp_s3_4k",
        "board": "M5StampS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5StampS3",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stamp_s3_4k_ili9341",
        "board": "M5StampS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5StampS3",
        "version": "1.0.1-4K-LCD",
    },
    # M5Cardputer (ESP32-S3) - 2 variants (no external ILI9341)
    {
        "id": "m5cardputer_1k",
        "board": "M5Cardputer",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5Cardputer",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5cardputer_4k",
        "board": "M5Cardputer",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5Cardputer",
        "version": "1.0.1-4K",
    },
    # M5Cardputer-Adv (ESP32-S3) - 4 variants
    {
        "id": "m5cardputer_adv_1k",
        "board": "M5Cardputer-Adv",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER_ADV",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5Cardputer-Adv",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5cardputer_adv_1k_ili9341",
        "board": "M5Cardputer-Adv",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER_ADV -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Cardputer-Adv",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5cardputer_adv_4k",
        "board": "M5Cardputer-Adv",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER_ADV -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5Cardputer-Adv",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5cardputer_adv_4k_ili9341",
        "board": "M5Cardputer-Adv",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cardputer:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CARDPUTER_ADV -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Cardputer-Adv",
        "version": "1.0.1-4K-LCD",
    },
    # M5StickC Plus2 (ESP32) - 4 variants
    {
        "id": "m5stickc_plus2_1k",
        "board": "M5StickC Plus2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus2:PartitionScheme=huge_app,PSRAM=disabled",
        "flags": "-DIJ_BOARD_STICKC_PLUS2",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5StickC Plus2",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stickc_plus2_1k_ili9341",
        "board": "M5StickC Plus2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus2:PartitionScheme=huge_app,PSRAM=disabled",
        "flags": "-DIJ_BOARD_STICKC_PLUS2 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5StickC Plus2",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stickc_plus2_4k",
        "board": "M5StickC Plus2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus2:PartitionScheme=huge_app,PSRAM=disabled",
        "flags": "-DIJ_BOARD_STICKC_PLUS2 -DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5StickC Plus2",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stickc_plus2_4k_ili9341",
        "board": "M5StickC Plus2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus2:PartitionScheme=huge_app,PSRAM=disabled",
        "flags": "-DIJ_BOARD_STICKC_PLUS2 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5StickC Plus2",
        "version": "1.0.1-4K-LCD",
    },
    # M5StickS3 (ESP32-S3) - 4 variants
    {
        "id": "m5stick_s3_1k",
        "board": "M5StickS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICK_S3",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5StickS3",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stick_s3_1k_ili9341",
        "board": "M5StickS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICK_S3 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5StickS3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stick_s3_4k",
        "board": "M5StickS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICK_S3 -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5StickS3",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stick_s3_4k_ili9341",
        "board": "M5StickS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICK_S3 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5StickS3",
        "version": "1.0.1-4K-LCD",
    },
    # M5Stack Core2 (ESP32) - 4 variants
    {
        "id": "m5stack_core2_1k",
        "board": "M5Stack Core2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORE2",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stack Core2",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stack_core2_1k_ili9341",
        "board": "M5Stack Core2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORE2 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stack Core2",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stack_core2_4k",
        "board": "M5Stack Core2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORE2 -DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stack Core2",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stack_core2_4k_ili9341",
        "board": "M5Stack Core2",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORE2 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stack Core2",
        "version": "1.0.1-4K-LCD",
    },
    # M5Stack CoreS3 (ESP32-S3) - 4 variants
    {
        "id": "m5stack_cores3_1k",
        "board": "M5Stack CoreS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cores3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORES3",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stack CoreS3",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stack_cores3_1k_ili9341",
        "board": "M5Stack CoreS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cores3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORES3 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stack CoreS3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stack_cores3_4k",
        "board": "M5Stack CoreS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cores3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORES3 -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stack CoreS3",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stack_cores3_4k_ili9341",
        "board": "M5Stack CoreS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:cores3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_CORES3 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stack CoreS3",
        "version": "1.0.1-4K-LCD",
    },
    # M5Atom Echo (ESP32-PICO-D4) - 2 variants
    {
        "id": "m5atom_echo_1k",
        "board": "M5Atom Echo",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_ATOM_ECHO",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5Atom Echo",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5atom_echo_4k",
        "board": "M5Atom Echo",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_ATOM_ECHO -DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5Atom Echo",
        "version": "1.0.1-4K",
    },
    # M5StickC (ESP32) - 4 variants
    {
        "id": "m5stickc_1k",
        "board": "M5StickC",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICKC",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5StickC",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stickc_1k_ili9341",
        "board": "M5StickC",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICKC -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5StickC",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stickc_4k",
        "board": "M5StickC",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICKC -DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5StickC",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stickc_4k_ili9341",
        "board": "M5StickC",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_STICKC -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5StickC",
        "version": "1.0.1-4K-LCD",
    },
    # M5StickC Plus (ESP32) - 4 variants
    {
        "id": "m5stickc_plus_1k",
        "board": "M5StickC Plus",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus:PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5StickC Plus",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stickc_plus_1k_ili9341",
        "board": "M5StickC Plus",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus:PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5StickC Plus",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stickc_plus_4k",
        "board": "M5StickC Plus",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5StickC Plus",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stickc_plus_4k_ili9341",
        "board": "M5StickC Plus",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stickc_plus:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5StickC Plus",
        "version": "1.0.1-4K-LCD",
    },
    # M5Atom Lite / Matrix (ESP32) - 4 variants
    {
        "id": "m5atom_1k",
        "board": "M5Atom Lite / Matrix",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5Atom Lite/Matrix",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5atom_1k_ili9341",
        "board": "M5Atom Lite / Matrix",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Atom Lite/Matrix",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5atom_4k",
        "board": "M5Atom Lite / Matrix",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5Atom Lite/Matrix",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5atom_4k_ili9341",
        "board": "M5Atom Lite / Matrix",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:atom:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Atom Lite/Matrix",
        "version": "1.0.1-4K-LCD",
    },
    # M5AtomS3 (ESP32-S3) - 4 variants
    {
        "id": "m5atoms3_1k",
        "board": "M5AtomS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:atoms3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5AtomS3",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5atoms3_1k_ili9341",
        "board": "M5AtomS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:atoms3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5AtomS3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5atoms3_4k",
        "board": "M5AtomS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:atoms3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5AtomS3",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5atoms3_4k_ili9341",
        "board": "M5AtomS3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:atoms3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5AtomS3",
        "version": "1.0.1-4K-LCD",
    },
    # M5Stamp C3U (ESP32-C3, USB-CDC) - 4 variants
    {
        "id": "m5stamp_c3u_1k",
        "board": "M5Stamp C3U",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stamp C3U",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stamp_c3u_1k_ili9341",
        "board": "M5Stamp C3U",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stamp C3U",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stamp_c3u_4k",
        "board": "M5Stamp C3U",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stamp C3U",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stamp_c3u_4k_ili9341",
        "board": "M5Stamp C3U",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stamp C3U",
        "version": "1.0.1-4K-LCD",
    },
    # M5Stamp C3 (ESP32-C3, USB-UART) - 4 variants
    {
        "id": "m5stamp_c3_1k",
        "board": "M5Stamp C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=default,PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stamp C3",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stamp_c3_1k_ili9341",
        "board": "M5Stamp C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=default,PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stamp C3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stamp_c3_4k",
        "board": "M5Stamp C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=default,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stamp C3",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stamp_c3_4k_ili9341",
        "board": "M5Stamp C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=default,PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stamp C3",
        "version": "1.0.1-4K-LCD",
    },
    # M5Stamp Pico (ESP32) - 4 variants
    {
        "id": "m5stamp_pico_1k",
        "board": "M5Stamp Pico",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for M5Stamp Pico",
        "version": "1.0.1-1K",
    },
    {
        "id": "m5stamp_pico_1k_ili9341",
        "board": "M5Stamp Pico",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for M5Stamp Pico",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "m5stamp_pico_4k",
        "board": "M5Stamp Pico",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for M5Stamp Pico",
        "version": "1.0.1-4K",
    },
    {
        "id": "m5stamp_pico_4k_ili9341",
        "board": "M5Stamp Pico",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for M5Stamp Pico",
        "version": "1.0.1-4K-LCD",
    },
    # Generic ESP32 (ESP-WROOM-32 / DevKitC, UART0) - 4 variants
    {
        "id": "generic_esp32_1k",
        "board": "Generic ESP32",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K) for Generic ESP32",
        "version": "1.0.1-1K",
    },
    {
        "id": "generic_esp32_1k_ili9341",
        "board": "Generic ESP32",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for Generic ESP32",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "generic_esp32_4k",
        "board": "Generic ESP32",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32 -DIJ_4K_MODE=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K) for Generic ESP32",
        "version": "1.0.1-4K",
    },
    {
        "id": "generic_esp32_4k_ili9341",
        "board": "Generic ESP32",
        "chipFamily": "ESP32",
        "fqbn": "m5stack:esp32:stamp_pico:PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x1000,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for Generic ESP32",
        "version": "1.0.1-4K-LCD",
    },
    # Generic ESP32-C3 (SuperMini / XIAO ESP32C3 / DevKitM, USB-CDC) - 4 variants
    {
        "id": "generic_esp32c3_1k",
        "board": "Generic ESP32-C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32C3",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for Generic ESP32-C3",
        "version": "1.0.1-1K",
    },
    {
        "id": "generic_esp32c3_1k_ili9341",
        "board": "Generic ESP32-C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32C3 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for Generic ESP32-C3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "generic_esp32c3_4k",
        "board": "Generic ESP32-C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32C3 -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for Generic ESP32-C3",
        "version": "1.0.1-4K",
    },
    {
        "id": "generic_esp32c3_4k_ili9341",
        "board": "Generic ESP32-C3",
        "chipFamily": "ESP32-C3",
        "fqbn": "m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32C3 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for Generic ESP32-C3",
        "version": "1.0.1-4K-LCD",
    },
    # Generic ESP32-S3 (DevKitC-1, USB-CDC) - 4 variants
    {
        "id": "generic_esp32s3_1k",
        "board": "Generic ESP32-S3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32S3",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K) for Generic ESP32-S3",
        "version": "1.0.1-1K",
    },
    {
        "id": "generic_esp32s3_1k_ili9341",
        "board": "Generic ESP32-S3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32S3 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (1K + Ext ILI9341) for Generic ESP32-S3",
        "version": "1.0.1-1K-LCD",
    },
    {
        "id": "generic_esp32s3_4k",
        "board": "Generic ESP32-S3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32S3 -DIJ_4K_MODE=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K) for Generic ESP32-S3",
        "version": "1.0.1-4K",
    },
    {
        "id": "generic_esp32s3_4k_ili9341",
        "board": "Generic ESP32-S3",
        "chipFamily": "ESP32-S3",
        "fqbn": "m5stack:esp32:stamp_s3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=huge_app",
        "flags": "-DIJ_BOARD_GENERIC_ESP32S3 -DIJ_4K_MODE=1 -DIJ_EXT_ILI9341=1",
        "boot_offset": 0x0,
        "name": "MisoJam M5 1.0.1 (4K + Ext ILI9341) for Generic ESP32-S3",
        "version": "1.0.1-4K-LCD",
    },
]


def merge_bins(parts, out_path):
    """Merge (offset, file_path) tuples into a single 0x0-based binary padded with 0xFF."""
    segments = []
    max_end = 0
    for offset, path in parts:
        with open(path, "rb") as f:
            data = f.read()
        segments.append((offset, data))
        end = offset + len(data)
        if end > max_end:
            max_end = end

    buf = bytearray([0xFF] * max_end)
    for offset, data in segments:
        buf[offset : offset + len(data)] = data

    with open(out_path, "wb") as f:
        f.write(buf)
    return max_end


def main():
    os.makedirs(FW_DIR, exist_ok=True)
    os.makedirs(MANIFEST_DIR, exist_ok=True)

    filter_ids = set(a for a in sys.argv[1:] if not a.startswith("--")) or None
    force = "--force" in sys.argv[1:]

    for v in VARIANTS:
        vid = v["id"]
        if filter_ids and vid not in filter_ids:
            continue

        merged_name = f"{vid}_merged.bin"
        merged_path = os.path.join(FW_DIR, merged_name)
        manifest_path = os.path.join(MANIFEST_DIR, f"{vid}.json")
        if not force and os.path.exists(merged_path) and os.path.exists(manifest_path):
            print(f"=== Skipping {vid} (already built) ===", flush=True)
            continue

        out_dir = os.path.join(SKETCH_DIR, "build", vid)
        extra_flags = f"{INC_FLAGS} {v['flags']}".strip()
        cmd = [
            "arduino-cli",
            "compile",
            "--fqbn",
            v["fqbn"],
            "--output-dir",
            out_dir,
            "--build-property",
            f"compiler.c.extra_flags={extra_flags}",
            "--build-property",
            f"compiler.cpp.extra_flags={extra_flags}",
            SKETCH_DIR,
        ]
        print(f"=== Building {vid} ({v['name']}) ===", flush=True)
        res = subprocess.run(cmd)
        if res.returncode != 0:
            print(f"Retrying {vid} after cleaning arduino cache...", flush=True)
            subprocess.run(["rm", "-rf", os.path.expanduser("~/Library/Caches/arduino/sketches")], check=False)
            res = subprocess.run(cmd)
        if res.returncode != 0:
            print(f"FAILED: {vid}", file=sys.stderr)
            sys.exit(res.returncode)

        bootloader = os.path.join(out_dir, "ijm5stack.ino.bootloader.bin")
        partitions = os.path.join(out_dir, "ijm5stack.ino.partitions.bin")
        app_bin = os.path.join(out_dir, "ijm5stack.ino.bin")

        total_size = merge_bins(
            [
                (v["boot_offset"], bootloader),
                (0x8000, partitions),
                (0xE000, BOOT_APP0),
                (0x10000, app_bin),
            ],
            merged_path,
        )
        print(f"  Merged -> {merged_path} ({total_size} bytes)", flush=True)

        manifest = {
            "name": v["name"],
            "version": v["version"],
            "new_install_prompt_erase": True,
            "builds": [
                {
                    "chipFamily": v["chipFamily"],
                    "parts": [
                        {
                            "path": f"../firmware/{merged_name}",
                            "offset": 0,
                        }
                    ],
                }
            ],
        }
        with open(manifest_path, "w", encoding="utf-8") as f:
            json.dump(manifest, f, indent=2, ensure_ascii=False)
        print(f"  Manifest -> {manifest_path}", flush=True)

    print("ALL DONE!", flush=True)


if __name__ == "__main__":
    main()
