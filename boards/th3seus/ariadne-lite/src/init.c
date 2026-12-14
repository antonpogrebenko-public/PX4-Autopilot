/****************************************************************************
 *
 *   Copyright (c) 2012-2024 PX4 Development Team. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name PX4 nor the names of its contributors may be
 *    used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************/

/**
 * @file init.c
 *
 * Ariadne Lite board-specific initialization functions.
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/tasks.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <debug.h>
#include <errno.h>
#include <syslog.h>

#include <nuttx/board.h>
#include <nuttx/spi/spi.h>
#include <nuttx/i2c/i2c_master.h>
#include <nuttx/sdio.h>
#include <nuttx/mmcsd.h>
#include <nuttx/analog/adc.h>
#include <nuttx/mm/gran.h>

#include "chip.h"
#include "stm32_gpio.h"
#include "board_config.h"
#include <stm32_uart.h>

#include <arch/board/board.h>

#include <drivers/drv_hrt.h>
#include <drivers/drv_board_led.h>

#include <systemlib/px4_macros.h>

#include <px4_platform_common/init.h>
#include <px4_platform/board_dma_alloc.h>

#include <px4_arch/io_timer.h>

/****************************************************************************
 * Pre-Processor Definitions
 ****************************************************************************/

/**
 * Ideally we'd be able to get these from arm_internal.h,
 * but since we want to be able to disable the NuttX use
 * of leds for system indication at will and there is no
 * separate switch, we need to build independent of the
 * CONFIG_ARCH_LEDS configuration switch.
 */
__BEGIN_DECLS
extern void led_init(void);
extern void led_on(int led);
extern void led_off(int led);
__END_DECLS

/****************************************************************************
 * Private Data
 ****************************************************************************/

static struct spi_dev_s *spi1;
static struct spi_dev_s *spi2;
static struct spi_dev_s *spi4;

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/**
 * Perform peripheral reset
 */
__EXPORT void board_peripheral_reset(int ms)
{
	/* Set sensor power low */
	stm32_configgpio(GPIO_VDD_3V3_SENSORS_EN);
	stm32_gpiowrite(GPIO_VDD_3V3_SENSORS_EN, 0);

	/* Wait for the specified time */
	usleep(ms * 1000);
	syslog(LOG_DEBUG, "reset done, %d ms\n", ms);

	/* Re-enable sensor power */
	stm32_gpiowrite(GPIO_VDD_3V3_SENSORS_EN, 1);
}

/**
 * Handle resets to ensure PWM outputs are safe
 */
__EXPORT void board_on_reset(int status)
{
	/* Configure all timer outputs to be low on reset */
	for (int i = 0; i < DIRECT_PWM_OUTPUT_CHANNELS; ++i) {
		px4_arch_configgpio(io_timer_channel_get_gpio_output(i));
	}

	if (status >= 0) {
		up_mdelay(6);
	}
}

/**
 * STM32 board initialize function (called early in boot)
 */
__EXPORT void stm32_boardinitialize(void)
{
	/* Handle resets */
	board_on_reset(-1);

	/* Configure LEDs */
	board_autoled_initialize();

	/* Configure ADC pins */
	stm32_configgpio(GPIO_ADC1_IN2);   /* battery voltage */
	stm32_configgpio(GPIO_ADC1_IN3);   /* battery current */
	stm32_configgpio(GPIO_ADC1_IN4);   /* 5 V rail sense */

	/* Configure power supply GPIOs */
	stm32_configgpio(GPIO_VDD_3V3_SENSORS_EN);

	/* Configure SPI */
	stm32_spiinitialize();
}

/**
 * Board application initialization (called during init task)
 */
__EXPORT int board_app_initialize(uintptr_t arg)
{
	px4_platform_init();

	/* Configure the DMA allocator */
	if (board_dma_alloc_init() < 0) {
		syslog(LOG_ERR, "[boot] DMA alloc init failed\n");
	}

#if defined(SERIAL_HAVE_RXDMA)
	/* Set up the serial DMA polling at 1ms intervals */
	static struct hrt_call serial_dma_call;
	hrt_call_every(&serial_dma_call, 1000, 1000, (hrt_callout)stm32_serial_dma_poll, NULL);
#endif

	/* Initial LED state */
	drv_led_start();
	led_off(LED_BLUE);
	led_off(LED_GREEN);
	led_off(LED_RED);

	if (board_hardfault_init(2, true) != 0) {
		led_on(LED_RED);
	}

	/* Enable sensor power */
	stm32_gpiowrite(GPIO_VDD_3V3_SENSORS_EN, 1);

	/* Configure SPI-based devices */
	spi1 = stm32_spibus_initialize(1);

	if (!spi1) {
		syslog(LOG_ERR, "[boot] FAILED to initialize SPI port 1\n");
		led_on(LED_RED);
	}

	/* Default SPI1 to 10MHz */
	SPI_SETFREQUENCY(spi1, 10000000);
	SPI_SETBITS(spi1, 8);
	SPI_SETMODE(spi1, SPIDEV_MODE3);
	up_udelay(20);

	/* Get the SPI port for the FRAM */
	spi2 = stm32_spibus_initialize(2);

	if (!spi2) {
		syslog(LOG_ERR, "[boot] FAILED to initialize SPI port 2\n");
		led_on(LED_RED);
	}

	/* Default SPI2 to 37.5 MHz (40 MHz max) */
	SPI_SETFREQUENCY(spi2, 37500000);
	SPI_SETBITS(spi2, 8);
	SPI_SETMODE(spi2, SPIDEV_MODE3);

	/* Get the SPI port for the second internal sensor bus (IMU2 + mag) */
	spi4 = stm32_spibus_initialize(4);

	if (!spi4) {
		syslog(LOG_ERR, "[boot] FAILED to initialize SPI port 4\n");
		led_on(LED_RED);
	}

	/* Default SPI4 to 10MHz */
	SPI_SETFREQUENCY(spi4, 10000000);
	SPI_SETBITS(spi4, 8);
	SPI_SETMODE(spi4, SPIDEV_MODE3);

	/* Initialize SDIO and mount SD card */
	struct sdio_dev_s *sdio = sdio_initialize(0);

	if (!sdio) {
		syslog(LOG_ERR, "[boot] FAILED to initialize SDIO slot 0\n");
		led_on(LED_RED);

	} else {
		int ret = mmcsd_slotinitialize(0, sdio);

		if (ret != OK) {
			syslog(LOG_ERR, "[boot] FAILED to bind SDIO to MMC/SD slot 0: %d\n", ret);

		} else {
			sdio_mediachange(sdio, true);
		}
	}

	/* Configure MTD/FRAM - must be called after SPI buses are initialized */
	px4_platform_configure();

	return OK;
}
