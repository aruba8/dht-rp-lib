#include "dht11.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"

/* Timing constants (all in microseconds) */
#define DHT_STABILIZE_DELAY_US 100
#define DHT_START_SIGNAL_US 20000
#define DHT_HIGH_PULSE_US 30

/* A 0 bit holds the line high for ~26-28us, a 1 for ~70us. The decoder
 * measures each high pulse and splits the difference. */
#define DHT_BIT_THRESHOLD_US 50

/* Per-phase timeout for the response handshake and each bit slot. Real phases
 * last ~80us, so 500us is a 6x margin. This runs with interrupts disabled:
 * a 20ms budget here meant a missing or stuck sensor held IRQs off for tens
 * of milliseconds every retry, dragging the FreeRTOS tick and starving the
 * USB stack. Keep it small; fail fast and let the caller retry. */
#define DHT_TIMEOUT_US 500

/* DHT11 requires minimum 2 seconds between readings */
#define DHT_MIN_SAMPLING_INTERVAL_US 2000000

/* Track last read time to enforce minimum sampling interval */
static uint64_t last_read_time_us = 0;

/* Initialize the DHT11 GPIO pin (call once at startup) */
void dht11_init(uint pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

int read_dht_data(uint pin, dht_reading *result)
{
    uint8_t data[5] = {0, 0, 0, 0, 0};
    int read_success = 0;
    uint64_t timeout_start;

    /* Input validation */
    if (!result)
    {
        return 0;
    }

    /* Enforce minimum sampling interval (DHT11 datasheet requirement) */
    uint64_t now = time_us_64();
    if (last_read_time_us != 0)  /* skip the check on the first read */
    {
        uint64_t elapsed = now - last_read_time_us;
        if (elapsed < DHT_MIN_SAMPLING_INTERVAL_US)
        {
            return 0;  /* too soon after the last read */
        }
    }

    /* Ensure pin is in a known state before starting */
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
    busy_wait_us(DHT_STABILIZE_DELAY_US);

    /* Send start signal - set to output and pull low */
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
    busy_wait_us(DHT_START_SIGNAL_US);  /* 20ms low; DHT11 requires >18ms */

    /* Pull high briefly */
    gpio_put(pin, 1);
    busy_wait_us(DHT_HIGH_PULSE_US);

    /* Switch to input mode with pull-up */
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);

    /* CRITICAL SECTION START: timing-sensitive handshake and bit reading.
     * Interrupts are hard-disabled for the whole read so the microsecond
     * phases below keep their shape; every wait is bounded by
     * DHT_TIMEOUT_US so this window stays short even on failure. */
    uint32_t saved_irq = save_and_disable_interrupts();

    /* Wait for DHT response (should pull low within ~40us) */
    timeout_start = time_us_64();
    while (gpio_get(pin) == 1)
    {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US)
        {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    /* Wait for DHT to pull high (~80us low) */
    timeout_start = time_us_64();
    while (gpio_get(pin) == 0)
    {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US)
        {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    /* Wait for DHT to pull low again (~80us high, start of data) */
    timeout_start = time_us_64();
    while (gpio_get(pin) == 1)
    {
        if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US)
        {
            restore_interrupts(saved_irq);
            goto read_failed;
        }
    }

    /* Read 40 bits (5 bytes) */
    for (int i = 0; i < 40; i++)
    {
        /* Wait for start of bit: the ~50us low that precedes every bit */
        timeout_start = time_us_64();
        while (gpio_get(pin) == 0)
        {
            if ((time_us_64() - timeout_start) > DHT_TIMEOUT_US)
            {
                restore_interrupts(saved_irq);
                goto read_failed;
            }
        }

        /* Measure how long the line stays high: ~26-28us is a 0, ~70us a 1.
         * Measuring the whole pulse tolerates rise-time stretch from weak
         * pull-ups or cable capacitance, which a single sample at a fixed
         * point after the rising edge would misread. The same timestamp
         * bounds the phase timeout. */
        uint64_t high_start = time_us_64();
        while (gpio_get(pin) == 1)
        {
            if ((time_us_64() - high_start) > DHT_TIMEOUT_US)
            {
                restore_interrupts(saved_irq);
                goto read_failed;
            }
        }

        data[i / 8] <<= 1;
        if ((time_us_64() - high_start) > DHT_BIT_THRESHOLD_US)
        {
            data[i / 8] |= 1;
        }
    }

    /* CRITICAL SECTION END */
    restore_interrupts(saved_irq);

    /* Verify checksum */
    uint8_t checksum = (data[0] + data[1] + data[2] + data[3]) & 0xFF;
    if (data[4] == checksum)
    {
        result->humidity = (float)data[0] + (float)data[1] * 0.1;
        result->temperature_celsius = (float)data[2] + (float)data[3] * 0.1;
        read_success = 1;
        /* Update last successful read time */
        last_read_time_us = time_us_64();
    }

read_failed:
    /* Always restore pin to input with pull-up */
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);

    /* If the read failed, pause briefly so a tight retry loop cannot hog the
     * CPU. sleep_ms() does the right thing in every configuration: with the
     * Pico SDK time interop enabled (configSUPPORT_PICO_TIME_INTEROP) and the
     * FreeRTOS scheduler running it blocks the calling task; before the
     * scheduler starts, or on bare-metal, it busy-waits. */
    if (!read_success)
    {
        sleep_ms(10);
    }

    return read_success;
}

