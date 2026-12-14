/****************************************************************************
 *
 *   Copyright (c) 2024 PX4 Development Team. All rights reserved.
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
 * @file SSD1306.hpp
 *
 * Driver for the SSD1306 128x64 OLED display connected via I2C.
 * Displays flight mode and arming status from vehicle_status uORB topic.
 */

#pragma once

#include <drivers/device/i2c.h>
#include <drivers/drv_hrt.h>
#include <px4_platform_common/i2c_spi_buses.h>
#include <uORB/Subscription.hpp>
#include <uORB/topics/vehicle_status.h>

#define SSD1306_I2C_ADDR_DEFAULT	0x3C
#define SSD1306_DISPLAY_WIDTH		128
#define SSD1306_DISPLAY_PAGES		8	/* 64px / 8px per page */

class SSD1306 : public device::I2C, public I2CSPIDriver<SSD1306>
{
public:
	SSD1306(const I2CSPIDriverConfig &config);
	~SSD1306() override = default;

	static I2CSPIDriverBase *instantiate(const I2CSPIDriverConfig &config, int runtime_instance);
	static void print_usage();

	int		init() override;
	int		probe() override;

	void		RunImpl();

private:
	/* I2C transfer helpers */
	int		sendCommand(const uint8_t *cmds, size_t len);
	int		sendData(const uint8_t *data, size_t len);

	/* Display operations */
	int		initDisplay();
	void		clearDisplay();
	void		drawText(uint8_t col, uint8_t page, const char *str);
	void		updateDisplay();

	/* nav_state → human-readable string */
	static const char *nav_state_name(uint8_t state);

	uORB::Subscription	_vehicle_status_sub{ORB_ID(vehicle_status)};

	/* cached state to avoid redundant redraws */
	uint8_t		_last_nav_state{0xFF};
	uint8_t		_last_arming_state{0xFF};
	bool		_last_failsafe{false};
};
