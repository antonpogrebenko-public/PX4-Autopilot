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
 * @file bmp180.h
 *
 * Shared defines for the bmp180 driver.
 */
#pragma once

#include <px4_platform_common/i2c_spi_buses.h>

/* Register addresses */
#define BMP180_ADDR_CAL		0xAA	/* address of 11x 2 bytes calibration data */
#define BMP180_ADDR_ID		0xD0	/* chip id register */
#define BMP180_ADDR_RESET	0xE0	/* soft reset register */
#define BMP180_ADDR_CTRL	0xF4	/* control/measurement register */
#define BMP180_ADDR_DATA_MSB	0xF6	/* data MSB */
#define BMP180_ADDR_DATA_LSB	0xF7	/* data LSB */
#define BMP180_ADDR_DATA_XLSB	0xF8	/* data XLSB (pressure only) */

/* Fixed values */
#define BMP180_VALUE_ID		0x55	/* chip id */
#define BMP180_VALUE_RESET	0xB6	/* soft reset command */

/* Measurement commands (written to CTRL register 0xF4) */
#define BMP180_CMD_TEMP		0x2E	/* start temperature measurement */
#define BMP180_CMD_PRESS_OSS0	0x34	/* pressure, oversampling 0 (ultra low power) */
#define BMP180_CMD_PRESS_OSS1	0x74	/* pressure, oversampling 1 (standard) */
#define BMP180_CMD_PRESS_OSS2	0xB4	/* pressure, oversampling 2 (high resolution) */
#define BMP180_CMD_PRESS_OSS3	0xF4	/* pressure, oversampling 3 (ultra high res) */

/* Oversampling setting (0-3) */
#define BMP180_OSS		3	/* ultra high resolution */

/* Measurement wait times in microseconds */
#define BMP180_MT_TEMP		4500	/* temperature conversion time */
#define BMP180_MT_PRESS_OSS3	25500	/* pressure conversion time at OSS=3 */

namespace bmp180
{

#pragma pack(push,1)
struct calibration_s {
	int16_t ac1;
	int16_t ac2;
	int16_t ac3;
	uint16_t ac4;
	uint16_t ac5;
	uint16_t ac6;
	int16_t b1;
	int16_t b2;
	int16_t mb;
	int16_t mc;
	int16_t md;
}; // calibration data, 11 x 16-bit = 22 bytes

struct data_s {
	uint8_t msb;
	uint8_t lsb;
	uint8_t xlsb;
}; // raw data (up to 3 bytes)
#pragma pack(pop)

class IBMP180
{
public:
	virtual ~IBMP180() = default;

	virtual int init() = 0;

	// read reg value
	virtual uint8_t get_reg(uint8_t addr) = 0;

	// write reg value
	virtual int set_reg(uint8_t value, uint8_t addr) = 0;

	// bulk read of calibration data into buffer, return same pointer
	virtual bmp180::calibration_s *get_calibration(uint8_t addr) = 0;

	// bulk read of data into buffer, return same pointer
	virtual bmp180::data_s *get_data(uint8_t addr, uint8_t len) = 0;

	virtual uint32_t get_device_id() const = 0;

	virtual uint8_t get_device_address() const = 0;
};

} /* namespace */

/* interface factory */
#if defined(CONFIG_I2C)
extern bmp180::IBMP180 *bmp180_i2c_interface(uint8_t busnum, uint32_t device, int bus_frequency);
#endif // CONFIG_I2C
