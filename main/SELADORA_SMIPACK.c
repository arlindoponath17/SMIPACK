#include <stdio.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define IN1 13
#define IN2 14
#define IN3 27
#define IN4 26
#define IN5 36
#define IN6 39
#define IN7 34
#define IN8 35

#define DO1 21
#define DO2 19
#define DO3 18
#define DO4 5
#define DO5 32
#define DO6 33
#define DO7 25
#define DO8 23


void app_main(void)
{
    // Configurar entradas
    gpio_set_direction(IN1, GPIO_MODE_INPUT);
    gpio_set_direction(IN2, GPIO_MODE_INPUT);
    gpio_set_direction(IN3, GPIO_MODE_INPUT);
    gpio_set_direction(IN4, GPIO_MODE_INPUT);
    gpio_set_direction(IN5, GPIO_MODE_INPUT);
    gpio_set_direction(IN6, GPIO_MODE_INPUT);
    gpio_set_direction(IN7, GPIO_MODE_INPUT);
    gpio_set_direction(IN8, GPIO_MODE_INPUT);

    // Configurar saídas
    gpio_set_direction(DO1, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO2, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO3, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO4, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO5, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO6, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO7, GPIO_MODE_OUTPUT);
    gpio_set_direction(DO8, GPIO_MODE_OUTPUT);

    while(1) {
        // Se IN1 = true então DO1 = 1
        gpio_set_level(DO1, gpio_get_level(IN1));
        gpio_set_level(DO2, gpio_get_level(IN2));
        gpio_set_level(DO3, gpio_get_level(IN3));
        gpio_set_level(DO4, gpio_get_level(IN4));
        gpio_set_level(DO5, gpio_get_level(IN5));
        gpio_set_level(DO6, gpio_get_level(IN6));
        gpio_set_level(DO7, gpio_get_level(IN7));
        gpio_set_level(DO8, gpio_get_level(IN8));

        vTaskDelay(pdMS_TO_TICKS(10)); // Delay de 10ms
    }
}
