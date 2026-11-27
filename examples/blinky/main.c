/* Blinky: a FreeRTOS task toggles the LED on PA0 every 500 ms. */

#include "FreeRTOS.h"
#include "task.h"
#include "clock.h"
#include "gpio.h"

static const gpio_t led = {
    .port  = GPIOA,
    .pin   = GPIO_PIN_0,
    .mode  = GPIO_MODE_OUTPUT,
    .pupd  = GPIO_PUPD_NONE,
    .otype = GPIO_OTYPE_PP,
    .speed = GPIO_OSPEED_2MHZ,
    .af    = -1,
};

static void blink_task(void *parameters)
{
    for (;;) {
        gpio_toggle(&led);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void)
{
    clock_init();
    gpio_config(&led);

    xTaskCreate(blink_task, "blink", configMINIMAL_STACK_SIZE, NULL, 1, NULL);
    vTaskStartScheduler();

    for (;;) {
    }
}
