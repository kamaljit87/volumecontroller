// =============================================================
//  MaTouch ESP32-S3 AMOLED 1.8" FT3168 (MTEA18FT) pin map
//
//  Primary source: Makerfabs official pin_config.h
//    https://github.com/Makerfabs/MaTouch-ESP32-S3-AMOLED-with-Touch-1.8-FT3168
//    lib/Mylibrary/pin_config.h
//
//  Extra pins (LED, user button, touch reset, USB D+/D-):
//    Makerfabs schematic V1.0 (2024-08-05) as used by the working
//    SecureKey firmware on this same board. Official pin_config.h
//    does not list these.
//
//  Board identity: MTEA18FT only.
// =============================================================
#pragma once

// ---------------- Display SH8601 (QSPI) ------------------------------------
#define LCD_WIDTH       368
#define LCD_HEIGHT      448

#define LCD_CS          4
#define LCD_SCLK        5
#define LCD_SCK         LCD_SCLK
#define LCD_SDIO0       7
#define LCD_SDIO1       10
#define LCD_SDIO2       11
#define LCD_SDIO3       12
#define LCD_RST         40
#define LCD_EN          9     // O_PWR_EN — must be HIGH to power the panel

// ---------------- Capacitive Touch FT3168 (I2C 0x38) -----------------------
#define IIC_SDA         2
#define IIC_SCL         1
#define TP_INT          13
#define TP_RST          14    // schematic O_TP_RST (not in short official header)
#define FT3168_ADDR     0x38

// ---------------- On-board extras (schematic) ------------------------------
#define RGB_LED_PIN     3     // WS2812
#define RGB_LED_COUNT   1
#define USER_BTN_PIN    8     // SW2 "Key", active LOW
#define BOOT_BTN_PIN    0

// Native USB-C is wired to the ESP32-S3 USB PHY (not a UART bridge).
#define USB_DM          19
#define USB_DP          20
