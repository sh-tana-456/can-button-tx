#include <stdbool.h>
#include <stdint.h>

#include "can_config.h"
#include "driver/twai.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

enum {
    TX_PERIOD_MS = 10,
    BUTTON_DEBOUNCE_MS = 20,
};

_Static_assert(CAN_FRAME_ID >= 0 && CAN_FRAME_ID <= 0x7FF, "Use an 11-bit CAN ID");
_Static_assert(CAN_PAYLOAD_BYTES >= 1 && CAN_PAYLOAD_BYTES <= 8, "Use 1 to 8 data bytes");
_Static_assert(CAN_BUTTON_WIDTH >= 1 && CAN_BUTTON_WIDTH <= 64, "Invalid field width");
_Static_assert(CAN_BUTTON_START_BIT >= 0 &&
               CAN_BUTTON_START_BIT + CAN_BUTTON_WIDTH <= CAN_PAYLOAD_BYTES * 8,
               "Button field must fit in the payload");
_Static_assert(CAN_BUTTON_OFF_VALUE <= (UINT64_MAX >> (64 - CAN_BUTTON_WIDTH)) &&
               CAN_BUTTON_ON_VALUE <= (UINT64_MAX >> (64 - CAN_BUTTON_WIDTH)),
               "Button values must fit in the field");
_Static_assert(TX_PERIOD_MS * configTICK_RATE_HZ >= 1000 &&
               TX_PERIOD_MS * configTICK_RATE_HZ % 1000 == 0,
               "The FreeRTOS tick rate must represent 10 ms exactly");

static const char *TAG = "can_button_tx";

#if CONFIG_CAN_BUTTON_RATE_125
static const twai_timing_config_t can_timing = TWAI_TIMING_CONFIG_125KBITS();
#elif CONFIG_CAN_BUTTON_RATE_250
static const twai_timing_config_t can_timing = TWAI_TIMING_CONFIG_250KBITS();
#elif CONFIG_CAN_BUTTON_RATE_500
static const twai_timing_config_t can_timing = TWAI_TIMING_CONFIG_500KBITS();
#elif CONFIG_CAN_BUTTON_RATE_800
static const twai_timing_config_t can_timing = TWAI_TIMING_CONFIG_800KBITS();
#elif CONFIG_CAN_BUTTON_RATE_1000
static const twai_timing_config_t can_timing = TWAI_TIMING_CONFIG_1MBITS();
#else
#error Select a CAN bitrate in menuconfig
#endif

static twai_message_t make_frame(uint64_t value)
{
    twai_message_t frame = {
        .identifier = CAN_FRAME_ID,
        .data_length_code = CAN_PAYLOAD_BYTES,
        .ss = 1, // One attempt per period. Do not retry stale button states.
        .data = CAN_BASE_PAYLOAD,
    };

    for (unsigned offset = 0; offset < CAN_BUTTON_WIDTH; ++offset) {
        unsigned bit = CAN_BUTTON_START_BIT + offset;
        uint8_t mask = 1U << (bit % 8);
        uint8_t *byte = &frame.data[bit / 8];
        *byte &= (uint8_t)~mask;
        *byte |= ((value >> offset) & 1U) ? mask : 0;
    }
    return frame;
}

void app_main(void)
{
    const gpio_config_t button = {
        .pin_bit_mask = UINT64_C(1) << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));
    ESP_ERROR_CHECK(gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));

    twai_general_config_t can = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_GPIO, CAN_RX_GPIO,
                                                           TWAI_MODE_NORMAL);
    can.tx_queue_len = 0;
    can.rx_queue_len = 1;
    can.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;
    const twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    ESP_ERROR_CHECK(twai_driver_install(&can, &can_timing, &filter));
    ESP_ERROR_CHECK(twai_start());
    ESP_LOGI(TAG, "CAN ID 0x%03X, %d kbit/s, %d ms period",
             (unsigned)CAN_FRAME_ID, CONFIG_CAN_BUTTON_BITRATE_KBPS, TX_PERIOD_MS);

    const twai_message_t off_frame = make_frame(CAN_BUTTON_OFF_VALUE);
    const twai_message_t on_frame = make_frame(CAN_BUTTON_ON_VALUE);
    bool signal_on = false;
    bool button_pressed = gpio_get_level(BUTTON_GPIO) == 0;
    bool last_sample = button_pressed;
    bool bus_running = true;
    TickType_t next_sample = xTaskGetTickCount();
    TickType_t sample_changed = next_sample;

    for (;;) {
        TickType_t now = xTaskGetTickCount();
        bool sample = gpio_get_level(BUTTON_GPIO) == 0;
        if (sample != last_sample) {
            last_sample = sample;
            sample_changed = now;
        }
        if (sample != button_pressed && now - sample_changed >= pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS)) {
            button_pressed = sample;
            if (button_pressed) {
                signal_on = !signal_on;
                ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, signal_on));
            }
        }

        uint32_t alerts;
        if (twai_read_alerts(&alerts, 0) == ESP_OK) {
            if (alerts & TWAI_ALERT_BUS_OFF) {
                bus_running = false;
                ESP_LOGW(TAG, "CAN bus off. Starting recovery");
                ESP_ERROR_CHECK(twai_initiate_recovery());
            }
            if (alerts & TWAI_ALERT_BUS_RECOVERED) {
                ESP_ERROR_CHECK(twai_start());
                bus_running = true;
                ESP_LOGI(TAG, "CAN bus recovered");
            }
        }
        if (bus_running) {
            // Free the single RX slot. The application only uses transmitted data.
            twai_message_t unused_rx;
            (void)twai_receive(&unused_rx, 0);
            // Skip this slot if busy or if the bus just went off.
            esp_err_t result = twai_transmit(signal_on ? &on_frame : &off_frame, 0);
            if (result != ESP_FAIL && result != ESP_ERR_INVALID_STATE) {
                ESP_ERROR_CHECK(result);
            }
        }

        // Keep a steady cadence and skip missed slots instead of sending a burst.
        if (xTaskDelayUntil(&next_sample, pdMS_TO_TICKS(TX_PERIOD_MS)) == pdFALSE) {
            next_sample = xTaskGetTickCount();
            xTaskDelayUntil(&next_sample, pdMS_TO_TICKS(TX_PERIOD_MS));
        }
    }
}
