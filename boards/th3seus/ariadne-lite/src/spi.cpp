/****************************************************************************
 *
 *   Copyright (C) 2024 PX4 Development Team. All rights reserved.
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
 * @file spi.cpp
 *
 * Ariadne Lite SPI bus and device configuration
 *
 * The board has two internal sensor buses, not one:
 *
 * SPI1 (internal bus 1):
 *   - ICM-42670-P (Gyro/Accel, IMU1) - CS: PA15, DRDY: PB0
 *   - MS5611      (Baro)             - CS: PD7
 *
 * SPI2 (FRAM):
 *   - FM25V02A-GTR (FRAM 32KB)       - CS: PD10
 *
 * SPI4 (a second internal sensor bus, not an external port):
 *   - ICM-42670-P (Gyro/Accel, IMU2) - CS: PE4, DRDY: PD15
 *   - LIS3MDL     (Mag)              - CS: PC15, DRDY: PB1
 *
 * The external SPI connector (J403) shares SPI4 SCK/MISO/MOSI
 * lines with IMU2+mag, via its own CS on PC1. It is
 * deliberately *not* described in this table: px4_spi_bus_t is external
 * XOR internal per table entry, and the NuttX chip-select glue keeps
 * exactly one table entry per physical bus number
 * (platforms/nuttx/src/px4/stm/stm32_common/spi/spi.cpp, _spi_bus1.._spi_bus6).
 * A second entry reusing bus 4 silently wins that assignment, so
 * stm32_spiinitialize() configures only PC1 as a CS output and
 * stm32_spi4select() never finds IMU2's or the mag's devid -- leaving
 * both internal SPI4 sensors permanently deselected. Note that
 * validateSPIConfig() does not catch this: it only checks that each
 * CONFIG_STM32F7_SPIx has at least one matching entry.
 *
 * Supporting a shared-bus external connector needs a platform change
 * (per-bus entry lists), not a board-level one.
 */

#include <nuttx/spi/spi.h>
#include <px4_arch/spi_hw_description.h>
#include <drivers/drv_sensor.h>

constexpr px4_spi_bus_t px4_spi_buses[SPI_BUS_MAX_BUS_ITEMS] = {
	/* SPI1: IMU1 + baro */
	initSPIBus(SPI::Bus::SPI1, {
		/* ICM-42670-P Gyro/Accel (IMU1) - CS on PA15, DRDY on PB0 */
		initSPIDevice(DRV_IMU_DEVTYPE_ICM42670P, SPI::CS{GPIO::PortA, GPIO::Pin15}, SPI::DRDY{GPIO::PortB, GPIO::Pin0}),
		/* MS5611 Barometer - CS on PD7 */
		initSPIDevice(DRV_BARO_DEVTYPE_MS5611, SPI::CS{GPIO::PortD, GPIO::Pin7}),
	}, {GPIO::PortE, GPIO::Pin3}),  /* sensors power enable */

	/* SPI2 - FRAM */
	initSPIBus(SPI::Bus::SPI2, {
		/* FM25V02A-GTR FRAM (32KB) - CS on PD10 */
		initSPIDevice(SPIDEV_FLASH(0), SPI::CS{GPIO::PortD, GPIO::Pin10}),
	}),

	/* SPI4: IMU2 (second ICM-42670-P) + mag */
	initSPIBus(SPI::Bus::SPI4, {
		/* ICM-42670-P Gyro/Accel (IMU2) - CS on PE4, DRDY on PD15 */
		initSPIDevice(DRV_IMU_DEVTYPE_ICM42670P, SPI::CS{GPIO::PortE, GPIO::Pin4}, SPI::DRDY{GPIO::PortD, GPIO::Pin15}),
		/* LIS3MDL Magnetometer - CS on PC15, DRDY on PB1 */
		initSPIDevice(DRV_MAG_DEVTYPE_LIS3MDL, SPI::CS{GPIO::PortC, GPIO::Pin15}, SPI::DRDY{GPIO::PortB, GPIO::Pin1}),
	}),
};

static constexpr bool unused = validateSPIConfig(px4_spi_buses);
