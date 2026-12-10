#pragma once

#include <stdint.h>
#include "driver/gpio.h"

// ESP32 GPIO numbers. Button connects to GND when pressed.
#define BUTTON_GPIO GPIO_NUM_27
#define LED_GPIO    GPIO_NUM_25
#define CAN_TX_GPIO GPIO_NUM_21
#define CAN_RX_GPIO GPIO_NUM_22

// Classic CAN standard frame. Only the first CAN_PAYLOAD_BYTES are sent.
#define CAN_FRAME_ID      0x505
#define CAN_PAYLOAD_BYTES 8
#define CAN_BASE_PAYLOAD  {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}

// Bit 0 is the LSB of byte 0. The least significant bit of the value goes
// at CAN_BUTTON_START_BIT. Fields can span bytes.
#define CAN_BUTTON_START_BIT     40
#define CAN_BUTTON_WIDTH          4
#define CAN_BUTTON_OFF_VALUE     UINT64_C(0x0)
#define CAN_BUTTON_ON_VALUE      UINT64_C(0xF)
