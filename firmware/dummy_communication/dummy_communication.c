#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "max31865.h"
#include "bme280.h"
#include "ds18b20.h"

#define MAX_TEMP 8500 // Encoded for the rounded numbers
#define MIN_TEMP -4000 // Encoded for the rounded numbers
#define BME280_SDA_PIN 4
#define BME280_SCL_PIN 5
#define DOOR_SWITCH_PIN 2  // Pico physical pin 4 (GP2), CTEC DOOR_SW
#define DS18B20_DATA_PIN 6 // Pico physical pin 9 (GP6), external temperature

float setpoint = 25.0;
static max31865_t rtd_sensor;
static bool rtd_ready = false;
static bme280_t humidity_sensor;
static bool bme280_ready = false;
static bme280_error_t bme280_init_error = BME280_ERROR_NONE;
static bool ds18b20_ready = false;

void setup() {
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    // Door sensor digital output (D0) is connected to the schematic's DOOR_SW.
    gpio_init(DOOR_SWITCH_PIN);
    gpio_set_dir(DOOR_SWITCH_PIN, GPIO_IN);
    gpio_pull_up(DOOR_SWITCH_PIN);

    ds18b20_ready = ds18b20_init(DS18B20_DATA_PIN);

    // CTEC schematic: GP16=MISO, GP17=CS, GP18=SCK, GP19=MOSI.
    // GP20/DRDY is optional; conversion data is polled below.
    rtd_ready = max31865_init(&rtd_sensor,
                              spi0,
                              16, 17, 18, 19,
                              4300.0f,
                              1000.0f);
    bme280_ready = bme280_init(&humidity_sensor,
                               i2c0,
                               BME280_SDA_PIN,
                               BME280_SCL_PIN,
                               100000,
                               &bme280_init_error);
    printf("INFO:MAX31865,%s\n", rtd_ready ? "READY" : "INIT_ERROR");
    printf("INFO:DOOR_SWITCH,GP2,RAW_LEVEL\n");
    printf("INFO:DS18B20,%s,GP6\n", ds18b20_ready ? "READY" : "INIT_ERROR");
    printf("INFO:BME280_BUS,I2C0,GP4_SDA,GP5_SCL\n");
    if (bme280_ready) {
        printf("INFO:BME280,READY,I2C,0x%02X\n", humidity_sensor.address);
    } else {
        printf("INFO:BME280,INIT_ERROR,%s,PROBE=0x%02X,ID=0x%02X\n",
               bme280_error_string(bme280_init_error),
               humidity_sensor.probe_address,
               humidity_sensor.observed_chip_id);
    }
}

// If anything is obtained through the USB communication, interpret that as the setpoint temperature
void set_temperature(int c) {
    setpoint = 0;
    bool is_positive = true;
    if (c == '-') is_positive = false;

    while (c != '\n') {
        // Handle error, PC should try again
        if (c == PICO_ERROR_TIMEOUT) {
            printf("NOK\n");
            return;
        };

        if (c >= '0' && c <= '9') setpoint = setpoint*10 + (c - '0');

        if ((is_positive && setpoint > MAX_TEMP) || (!is_positive && -1*setpoint < MIN_TEMP)) {
            printf("NOK\n");
            return;
        }
        c = getchar_timeout_us(500);
    }
    setpoint /= 100;
    setpoint *= is_positive ? 1 : -1;
    printf("OK %f\n", setpoint);
}

// DATA fields are PT1000 temperature, BME280 temperature/RH, and DS18B20 temperature.
// A missing/invalid sensor is represented by NA so other readings are retained.
void read_sensor_data() {
    float chamber_temp_c = 0.0f;
    bool chamber_ok = false;
    uint8_t fault = 0;
    if (!rtd_ready) {
        printf("FAULT:MAX31865_INIT\n");
    } else if (!max31865_read_temperature(&rtd_sensor, &chamber_temp_c, &fault)) {
        printf("FAULT:MAX31865,%02X\n", fault);
    } else {
        chamber_ok = true;
    }

    float bme_temp_c = 0.0f;
    float relative_humidity = 0.0f;
    bool bme_ok = false;
    if (!bme280_ready) {
        printf("FAULT:BME280_INIT,%s,PROBE=0x%02X,ID=0x%02X\n",
               bme280_error_string(bme280_init_error),
               humidity_sensor.probe_address,
               humidity_sensor.observed_chip_id);
    } else {
        bme280_error_t bme_error = BME280_ERROR_NONE;
        bme_ok = bme280_read_temperature_humidity(&humidity_sensor,
                                                   &bme_temp_c,
                                                   &relative_humidity,
                                                   &bme_error);
        if (!bme_ok) {
            printf("FAULT:BME280,%s\n", bme280_error_string(bme_error));
        }
    }

    float external_temp_c = 0.0f;
    bool ds18b20_ok = false;
    ds18b20_error_t ds18b20_error = DS18B20_ERROR_NONE;
    if (!ds18b20_ready) {
        printf("FAULT:DS18B20_INIT\n");
    } else {
        ds18b20_ok = ds18b20_read_temperature(DS18B20_DATA_PIN,
                                              &external_temp_c,
                                              &ds18b20_error);
        if (!ds18b20_ok) {
            printf("FAULT:DS18B20,%s\n",
                   ds18b20_error == DS18B20_ERROR_CRC ? "CRC" : "NO_PRESENCE");
        }
    }

    printf("DATA:");
    if (chamber_ok) printf("%.2f", chamber_temp_c);
    else printf("NA");
    printf(",");
    if (bme_ok) printf("%.2f", bme_temp_c);
    else printf("NA");
    printf(",");
    if (bme_ok) printf("%.2f", relative_humidity);
    else printf("NA");
    printf(",");
    if (ds18b20_ok) printf("%.2f", external_temp_c);
    else printf("NA");
    printf("\n");
}


int main() {
    setup();
    int i = 0;
    
    while (true) {
        int c = getchar_timeout_us(0);  // non-blocking
        if (c != PICO_ERROR_TIMEOUT) {
            set_temperature(c);
        }

        // LED toggles any time there is any reading, to show that it is working
        gpio_put(PICO_DEFAULT_LED_PIN, (i++)%2 == 0);

        read_sensor_data();
        printf("DOOR:%d\n", gpio_get(DOOR_SWITCH_PIN));

        sleep_ms(250);
    }
}
