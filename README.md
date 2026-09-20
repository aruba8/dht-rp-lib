# DHT11 Temperature & Humidity Sensor Library

A robust, production-ready DHT11 sensor library for Raspberry Pi Pico (RP2040/RP2350) that works with or without FreeRTOS.

## Features

- ✅ **Configurable GPIO pin** - Connect DHT11 to any GPIO pin
- ✅ **FreeRTOS compatible** - Works with or without FreeRTOS (via the Pico SDK time interop)
- ✅ **Bare-metal support** - Works without RTOS
- ✅ **Accurate timing** - Uses `time_us_64()` for precise timeout detection
- ✅ **Sampling interval enforcement** - Prevents reads faster than DHT11's 2-second minimum
- ✅ **Robust error handling** - NULL pointer checks, checksum validation, timeout protection
- ✅ **Well-documented** - Clear API with named constants
- ✅ **Production-ready** - Safe, reliable, and maintainable code

## Hardware Setup

### Connections

```
DHT11 Sensor          Raspberry Pi Pico
-----------           -----------------
VCC (Pin 1)    --->   3.3V or 5V
DATA (Pin 2)   --->   Any GPIO (e.g., GPIO 15)
NC (Pin 3)     --->   Not connected
GND (Pin 4)    --->   GND
```

### Pull-up Resistor

The DHT11 data line requires a pull-up resistor:
- **4.7kΩ to 10kΩ** resistor between DATA and VCC
- Many DHT11 modules have this built-in
- The library enables internal pull-up, but external is recommended for reliability

## Installation

### Using CMake

Add the library as a subdirectory in your `CMakeLists.txt`:

```cmake
# Add DHT11 library
add_subdirectory(libs/dht11)

# Link to your executable
target_link_libraries(your_project
    dht11
)
```

## API Reference

### Data Structure

```c
typedef struct {
    float humidity;              // Relative humidity (0-100%)
    float temperature_celsius;   // Temperature in Celsius
} dht_reading;
```

### Functions

#### `void dht11_init(uint pin)`

Initialize the DHT11 sensor on the specified GPIO pin.

**Parameters:**
- `pin` - GPIO pin number where DHT11 data line is connected

**Example:**
```c
#define DHT_PIN 15
dht11_init(DHT_PIN);
```

**Note:** Call this once during startup before reading data.

---

#### `int read_dht_data(uint pin, dht_reading *result)`

Read temperature and humidity from the DHT11 sensor.

**Parameters:**
- `pin` - GPIO pin number where DHT11 data line is connected
- `result` - Pointer to `dht_reading` structure to store the result

**Returns:**
- `1` on success
- `0` on failure (timeout, checksum error, NULL pointer, or sampling interval violation)

**Example:**
```c
dht_reading reading;
if (read_dht_data(DHT_PIN, &reading)) {
    printf("Temperature: %.1f°C, Humidity: %.1f%%\n", 
           reading.temperature_celsius, reading.humidity);
} else {
    printf("Failed to read sensor\n");
}
```

**Important:** DHT11 requires minimum 2 seconds between readings. Calls made sooner will fail.

## Usage Examples

### Basic Example (Bare-metal)

```c
#include <stdio.h>
#include "pico/stdlib.h"
#include "dht11.h"

#define DHT_PIN 15

int main() {
    stdio_init_all();
    
    // Initialize DHT11
    dht11_init(DHT_PIN);
    
    printf("DHT11 Sensor Ready\n");
    sleep_ms(2000);  // Wait for sensor to stabilize
    
    dht_reading reading;
    
    while (true) {
        if (read_dht_data(DHT_PIN, &reading)) {
            printf("Temperature: %.1f°C, Humidity: %.1f%%\n", 
                   reading.temperature_celsius, reading.humidity);
        } else {
            printf("Failed to read sensor\n");
        }
        
        sleep_ms(3000);  // Read every 3 seconds
    }
}
```

### FreeRTOS Example

```c
#include <stdio.h>
#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"

#define DHT_PIN 15

void dht_task(void *params) {
    dht11_init(DHT_PIN);
    dht_reading reading;
    
    while (true) {
        if (read_dht_data(DHT_PIN, &reading)) {
            printf("Temp: %.1f°C, Humidity: %.1f%%\n", 
                   reading.temperature_celsius, reading.humidity);
        }
        
        vTaskDelay(pdMS_TO_TICKS(3000));  // Read every 3 seconds
    }
}

int main() {
    stdio_init_all();
    
    xTaskCreate(dht_task, "DHT_Task", 256, NULL, 1, NULL);
    vTaskStartScheduler();
    
    while (true);
}
```

### Multiple Sensors

```c
#define DHT_PIN_1 15
#define DHT_PIN_2 16

// Initialize both sensors
dht11_init(DHT_PIN_1);
dht11_init(DHT_PIN_2);

dht_reading reading1, reading2;

// Read from both (with 2 second delays between reads for each sensor)
if (read_dht_data(DHT_PIN_1, &reading1)) {
    printf("Sensor 1: %.1f°C, %.1f%%\n", 
           reading1.temperature_celsius, reading1.humidity);
}

if (read_dht_data(DHT_PIN_2, &reading2)) {
    printf("Sensor 2: %.1f°C, %.1f%%\n", 
           reading2.temperature_celsius, reading2.humidity);
}
```

## Configuration

### Timing Constants

The library defines several timing constants that can be modified if needed:

```c
#define DHT_STABILIZE_DELAY_US 100      // Pin stabilization delay
#define DHT_START_SIGNAL_US 20000       // Start signal duration (20ms)
#define DHT_HIGH_PULSE_US 30            // High pulse duration
#define DHT_BIT_THRESHOLD_US 50         // Pulse width that separates a 0 from a 1
#define DHT_TIMEOUT_US 500             // Per-phase timeout (real phases last ~80us)
#define DHT_MIN_SAMPLING_INTERVAL_US 2000000  // Minimum 2 seconds between reads
```

### FreeRTOS Compatibility

The library has no FreeRTOS dependency and no RTOS-specific code. Its failure
path calls the SDK's `sleep_ms()`, which behaves correctly in every
configuration:

- **FreeRTOS with the Pico SDK time interop** (`configSUPPORT_PICO_TIME_INTEROP 1` in `FreeRTOSConfig.h`): `sleep_ms()` blocks the calling task at the FreeRTOS level, so other tasks keep running.
- **Bare-metal, or before the scheduler starts**: `sleep_ms()` busy-waits.

No configuration needed - it just works!

## Troubleshooting

### Common Issues

**Problem:** All reads fail with timeout

**Solutions:**
- Check wiring (VCC, GND, DATA pin)
- Verify GPIO pin number is correct
- Add external 4.7kΩ pull-up resistor
- Check power supply (3.3V or 5V)
- Wait 2 seconds after power-on before first read

---

**Problem:** Intermittent failures

**Solutions:**
- Add delay between reads (minimum 2 seconds required)
- Check for loose connections
- Ensure stable power supply
- Add decoupling capacitor (0.1µF) near sensor

---

**Problem:** Incorrect readings

**Solutions:**
- Verify checksum is enabled (library does this automatically)
- Check for electromagnetic interference
- Ensure sensor is not covered or blocked
- Wait for sensor to stabilize after power-on

---

**Problem:** "Too soon after last read" errors

**Solution:**
- DHT11 requires minimum 2 seconds between reads
- The library enforces this automatically
- Increase delay between `read_dht_data()` calls

## Technical Details

### DHT11 Specifications

- **Temperature Range:** 0-50°C (±2°C accuracy)
- **Humidity Range:** 20-90% RH (±5% accuracy)
- **Resolution:** 1°C temperature, 1% humidity
- **Sampling Rate:** Maximum 1 Hz (1 reading per second)
- **Recommended Rate:** 0.5 Hz (1 reading per 2 seconds)

### Communication Protocol

The DHT11 uses a custom single-wire protocol:
1. MCU sends start signal (low for 20ms, high for 30µs)
2. DHT11 responds with 80µs low + 80µs high
3. DHT11 sends 40 bits (5 bytes) of data
4. Each bit: 50µs low + 26-28µs high (0) or 70µs high (1)
5. Data format: [Humidity Int][Humidity Dec][Temp Int][Temp Dec][Checksum]

### Critical Section

During data reading, interrupts are disabled to ensure accurate timing:
- Uses `save_and_disable_interrupts()` / `restore_interrupts()`
- Critical section duration: ~5ms on a good read; a missing or stuck sensor
  aborts within ~500us per phase
- Required for microsecond-level timing precision

## License

This library is provided as-is for use with Raspberry Pi Pico projects.

## Contributing

Improvements and bug reports welcome! Key areas for contribution:
- Support for DHT22 sensor
- Enhanced error reporting
- Additional examples
- Performance optimizations

## Version History

### v1.2.0 (Current)
- ✅ Pulse-width bit decoding: measures each bit's high time against a 50us
  threshold, tolerating slow rise times that fixed-point sampling misread
- ✅ Per-phase timeout cut from 20ms to 500us, so a missing or stuck sensor
  aborts the interrupts-disabled section within ~1.5ms instead of tens of ms
- ✅ Removed the never-compiling FreeRTOS auto-detection branch; sleep_ms()
  already blocks correctly in FreeRTOS tasks via the Pico SDK time interop

### v1.1.0
- ✅ Configurable GPIO pin support
- ✅ Minimum sampling interval enforcement
- ✅ Improved timeout implementation with `time_us_64()`
- ✅ NULL pointer validation
- ✅ Magic numbers replaced with named constants
- ✅ FreeRTOS optional support

### v1.0.0
- Initial release
- Basic DHT11 reading functionality
- FreeRTOS hard dependency

