#pragma once

/* Pinout from hw/railway_crossing_gate.kicad_sch (U3, ESP32-C3-WROOM-02) */

#include "driver/gpio.h"

/* Lights: low-side N-MOSFETs, HIGH = on */
#define PIN_RED_LIGHT_L     GPIO_NUM_3   /* 100k pull-down: off during reset */
#define PIN_RED_LIGHT_R     GPIO_NUM_8   /* strapping pin, 10k pull-up: ON during reset */
#define PIN_WHITE_LIGHT     GPIO_NUM_2   /* strapping pin, 10k pull-up: ON during reset */

/* Servo (J4) */
#define PIN_SERVO_PWM       GPIO_NUM_0

/* MAX98357A I2S amplifier */
#define PIN_I2S_BCLK        GPIO_NUM_4
#define PIN_I2S_LRCLK       GPIO_NUM_5
#define PIN_I2S_DIN         GPIO_NUM_7
#define PIN_AMP_SD_MODE     GPIO_NUM_6

/* Train sensors (J2): external 4k7 pull-ups, active LOW */
#define PIN_SENSOR_START    GPIO_NUM_1
#define PIN_SENSOR_STOP     GPIO_NUM_10
#define PIN_SENSOR_START_2  GPIO_NUM_18  /* USB D- */
#define PIN_SENSOR_STOP_2   GPIO_NUM_19  /* USB D+ */

/* Button SW1 to GND, also the BOOT strapping pin, active LOW */
#define PIN_BUTTON          GPIO_NUM_9

/* UART0 (J3): console and flashing */
#define PIN_UART_RX         GPIO_NUM_20
#define PIN_UART_TX         GPIO_NUM_21
