#ifndef DHT11_H
#define DHT11_H

#include <stdint.h>
#include "pico/types.h"

typedef struct {
    float humidity;
    float temperature_celsius;
} dht_reading;

// Initialize DHT11 GPIO pin (call once at startup)
// pin: GPIO pin number where DHT11 data line is connected
void dht11_init(uint pin);

// Read DHT11 sensor data
// pin: GPIO pin number where DHT11 data line is connected
// result: pointer to dht_reading structure to store the result
// Returns: 1 on success, 0 on failure (timeout, checksum error, or too soon after last read)
int read_dht_data(uint pin, dht_reading *result);

#endif
