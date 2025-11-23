#include "dht11.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include <stdio.h>

// Optional FreeRTOS support - only include if available
#ifdef FREERTOS_CONFIG_H
#include "FreeRTOS.h"
#include "task.h"
#define DHT11_HAS_FREERTOS 1
#else
#define DHT11_HAS_FREERTOS 0
#endif

// Timing constants (all in microseconds)
#define DHT_STABILIZE_DELAY_US 100
#define DHT_START_SIGNAL_US 20000
#define DHT_HIGH_PULSE_US 30
#define DHT_BIT_SAMPLE_TIME_US 35
#define DHT_TIMEOUT_US 20000

// DHT11 requires minimum 2 seconds between readings
#define DHT_MIN_SAMPLING_INTERVAL_US 2000000

// Track last read time to enforce minimum sampling interval
static uint64_t last_read_time_us = 0;

// Initialize the DHT11 GPIO pin (call once at startup)
void dht11_init(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

int read_dht_data(uint pin, dht_reading *result) {
    uint8_t data[5] = {0, 0, 0, 0, 0};
    int read_success = 0;
    uint64_t timeout_start;

    // Input validation
    if (!result) {
        return 0;
    }

    // Enforce minimum sampling interval (DHT11 datasheet requirement)
    uint64_t now = time_us_64();
    if (last_read_time_us != 0) {  // Skip check on first read
        uint64_t elapsed = now - last_read_time_us;
        if (elapsed < DHT_MIN_SAMPLING_INTERVAL_US) {
            return 0;  // Too soon after last read
        }
    }

    // Ensure pin is in a known state before starting
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
    busy_wait_us(DHT_STABILIZE_DELAY_US);

    // Send start signal - set to output and pull low
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
    busy_wait_us(DHT_START_SIGNAL_US);  // Pull low for 20ms (DHT11 requires >18ms)

    // Pull high briefly
    gpio_put(pin, 1);
    busy_wait_us(DHT_HIGH_PULSE_US);

    // Switch to input mode with pull-up
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);

    // CRITICAL SECTION START: Timing-sensitive handshake and bit reading
    // We need to disable interrupts to ensure accurate timing
    // For DHT11, we need absolute precision, so always use hardware interrupt disable
    uint32_t saved_irq = save_and_disable_interrupts();

    // Wait for DHT response (should pull low within ~40us)
    timeout_start = time_us_64();
    while (gpio_get(pin) == 1) {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US) {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    // Wait for DHT to pull high (~80us low)
    timeout_start = time_us_64();
    while (gpio_get(pin) == 0) {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US) {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    // Wait for DHT to pull low again (~80us high, start of data)
    timeout_start = time_us_64();
    while (gpio_get(pin) == 1) {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US) {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    // Read 40 bits (5 bytes)
    for (int i = 0; i < 40; i++) {
        // Wait for start of bit (low->high transition, ~50us low)
        timeout_start = time_us_64();
        while (gpio_get(pin) == 0) {
            if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US) {
                restore_interrupts(saved_irq);
                goto read_failed;
            }
        }

        // Measure high time to determine bit value
        // 0 = ~26-28us high, 1 = ~70us high
        // Sample at 35us to distinguish
        busy_wait_us(DHT_BIT_SAMPLE_TIME_US);

        data[i / 8] <<= 1;
        if (gpio_get(pin) == 1) {
            // Still high after 35us = bit is 1
            data[i / 8] |= 1;
        }

        // Wait for bit to finish (high->low transition)
        timeout_start = time_us_64();
        while (gpio_get(pin) == 1) {
            if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US) {
                // Don't fail here, just break - we already read the bit
                break;
            }
        }
    }

    // CRITICAL SECTION END
    restore_interrupts(saved_irq);

    // Verify checksum
    uint8_t checksum = (data[0] + data[1] + data[2] + data[3]) & 0xFF;
    if (data[4] == checksum) {
        result->humidity = (float)data[0] + (float)data[1] * 0.1;
        result->temperature_celsius = (float)data[2] + (float)data[3] * 0.1;
        read_success = 1;
        // Update last successful read time
        last_read_time_us = time_us_64();
    }

read_failed:
    // Always restore pin to input with pull-up
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);

    // If read failed, yield briefly before retrying
    // This prevents a tight retry loop from consuming too much CPU
    if (!read_success) {
#if DHT11_HAS_FREERTOS
        // When FreeRTOS is available, check if scheduler is running
        eTaskState scheduler_state = xTaskGetSchedulerState();
        if (scheduler_state != taskSCHEDULER_NOT_STARTED) {
            vTaskDelay(pdMS_TO_TICKS(10));  // Yield to other tasks
        } else {
            sleep_ms(10);  // Standard delay if scheduler not started
        }
#else
        // Without FreeRTOS, use standard delay
        sleep_ms(10);
#endif
    }

    return read_success;
}

