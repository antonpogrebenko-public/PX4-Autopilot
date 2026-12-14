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
 * @file SSD1306.cpp
 *
 * Driver for the SSD1306 128x64 OLED display connected via I2C.
 */

#include "SSD1306.hpp"

#include <string.h>
#include <px4_platform_common/log.h>

using namespace time_literals;

static constexpr uint32_t SSD1306_UPDATE_INTERVAL{250_ms};

/* --------------------------------------------------------------------------
 * Embedded 5x8 ASCII font — characters 0x20 (space) through 0x7F (DEL)
 * Each character: 5 column bytes, bit 0 = top pixel, bit 7 = bottom pixel
 * -------------------------------------------------------------------------- */
static const uint8_t font5x8[][5] = {
	{ 0x00, 0x00, 0x00, 0x00, 0x00 }, /* 0x20   */
	{ 0x00, 0x00, 0x5F, 0x00, 0x00 }, /* 0x21 ! */
	{ 0x00, 0x07, 0x00, 0x07, 0x00 }, /* 0x22 " */
	{ 0x14, 0x7F, 0x14, 0x7F, 0x14 }, /* 0x23 # */
	{ 0x24, 0x2A, 0x7F, 0x2A, 0x12 }, /* 0x24 $ */
	{ 0x23, 0x13, 0x08, 0x64, 0x62 }, /* 0x25 % */
	{ 0x36, 0x49, 0x55, 0x22, 0x50 }, /* 0x26 & */
	{ 0x00, 0x05, 0x03, 0x00, 0x00 }, /* 0x27 ' */
	{ 0x00, 0x1C, 0x22, 0x41, 0x00 }, /* 0x28 ( */
	{ 0x00, 0x41, 0x22, 0x1C, 0x00 }, /* 0x29 ) */
	{ 0x14, 0x08, 0x3E, 0x08, 0x14 }, /* 0x2A * */
	{ 0x08, 0x08, 0x3E, 0x08, 0x08 }, /* 0x2B + */
	{ 0x00, 0x50, 0x30, 0x00, 0x00 }, /* 0x2C , */
	{ 0x08, 0x08, 0x08, 0x08, 0x08 }, /* 0x2D - */
	{ 0x00, 0x60, 0x60, 0x00, 0x00 }, /* 0x2E . */
	{ 0x20, 0x10, 0x08, 0x04, 0x02 }, /* 0x2F / */
	{ 0x3E, 0x51, 0x49, 0x45, 0x3E }, /* 0x30 0 */
	{ 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 0x31 1 */
	{ 0x42, 0x61, 0x51, 0x49, 0x46 }, /* 0x32 2 */
	{ 0x21, 0x41, 0x45, 0x4B, 0x31 }, /* 0x33 3 */
	{ 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 0x34 4 */
	{ 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 0x35 5 */
	{ 0x3C, 0x4A, 0x49, 0x49, 0x30 }, /* 0x36 6 */
	{ 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 0x37 7 */
	{ 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 0x38 8 */
	{ 0x06, 0x49, 0x49, 0x29, 0x1E }, /* 0x39 9 */
	{ 0x00, 0x36, 0x36, 0x00, 0x00 }, /* 0x3A : */
	{ 0x00, 0x56, 0x36, 0x00, 0x00 }, /* 0x3B ; */
	{ 0x08, 0x14, 0x22, 0x41, 0x00 }, /* 0x3C < */
	{ 0x14, 0x14, 0x14, 0x14, 0x14 }, /* 0x3D = */
	{ 0x00, 0x41, 0x22, 0x14, 0x08 }, /* 0x3E > */
	{ 0x02, 0x01, 0x51, 0x09, 0x06 }, /* 0x3F ? */
	{ 0x32, 0x49, 0x79, 0x41, 0x3E }, /* 0x40 @ */
	{ 0x7E, 0x11, 0x11, 0x11, 0x7E }, /* 0x41 A */
	{ 0x7F, 0x49, 0x49, 0x49, 0x36 }, /* 0x42 B */
	{ 0x3E, 0x41, 0x41, 0x41, 0x22 }, /* 0x43 C */
	{ 0x7F, 0x41, 0x41, 0x22, 0x1C }, /* 0x44 D */
	{ 0x7F, 0x49, 0x49, 0x49, 0x41 }, /* 0x45 E */
	{ 0x7F, 0x09, 0x09, 0x09, 0x01 }, /* 0x46 F */
	{ 0x3E, 0x41, 0x49, 0x49, 0x7A }, /* 0x47 G */
	{ 0x7F, 0x08, 0x08, 0x08, 0x7F }, /* 0x48 H */
	{ 0x00, 0x41, 0x7F, 0x41, 0x00 }, /* 0x49 I */
	{ 0x20, 0x40, 0x41, 0x3F, 0x01 }, /* 0x4A J */
	{ 0x7F, 0x08, 0x14, 0x22, 0x41 }, /* 0x4B K */
	{ 0x7F, 0x40, 0x40, 0x40, 0x40 }, /* 0x4C L */
	{ 0x7F, 0x02, 0x0C, 0x02, 0x7F }, /* 0x4D M */
	{ 0x7F, 0x04, 0x08, 0x10, 0x7F }, /* 0x4E N */
	{ 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* 0x4F O */
	{ 0x7F, 0x09, 0x09, 0x09, 0x06 }, /* 0x50 P */
	{ 0x3E, 0x41, 0x51, 0x21, 0x5E }, /* 0x51 Q */
	{ 0x7F, 0x09, 0x19, 0x29, 0x46 }, /* 0x52 R */
	{ 0x46, 0x49, 0x49, 0x49, 0x31 }, /* 0x53 S */
	{ 0x01, 0x01, 0x7F, 0x01, 0x01 }, /* 0x54 T */
	{ 0x3F, 0x40, 0x40, 0x40, 0x3F }, /* 0x55 U */
	{ 0x1F, 0x20, 0x40, 0x20, 0x1F }, /* 0x56 V */
	{ 0x3F, 0x40, 0x38, 0x40, 0x3F }, /* 0x57 W */
	{ 0x63, 0x14, 0x08, 0x14, 0x63 }, /* 0x58 X */
	{ 0x07, 0x08, 0x70, 0x08, 0x07 }, /* 0x59 Y */
	{ 0x61, 0x51, 0x49, 0x45, 0x43 }, /* 0x5A Z */
	{ 0x00, 0x7F, 0x41, 0x41, 0x00 }, /* 0x5B [ */
	{ 0x02, 0x04, 0x08, 0x10, 0x20 }, /* 0x5C \ */
	{ 0x00, 0x41, 0x41, 0x7F, 0x00 }, /* 0x5D ] */
	{ 0x04, 0x02, 0x01, 0x02, 0x04 }, /* 0x5E ^ */
	{ 0x40, 0x40, 0x40, 0x40, 0x40 }, /* 0x5F _ */
	{ 0x00, 0x01, 0x02, 0x04, 0x00 }, /* 0x60 ` */
	{ 0x20, 0x54, 0x54, 0x54, 0x78 }, /* 0x61 a */
	{ 0x7F, 0x48, 0x44, 0x44, 0x38 }, /* 0x62 b */
	{ 0x38, 0x44, 0x44, 0x44, 0x20 }, /* 0x63 c */
	{ 0x38, 0x44, 0x44, 0x48, 0x7F }, /* 0x64 d */
	{ 0x38, 0x54, 0x54, 0x54, 0x18 }, /* 0x65 e */
	{ 0x08, 0x7E, 0x09, 0x01, 0x02 }, /* 0x66 f */
	{ 0x0C, 0x52, 0x52, 0x52, 0x3E }, /* 0x67 g */
	{ 0x7F, 0x08, 0x04, 0x04, 0x78 }, /* 0x68 h */
	{ 0x00, 0x44, 0x7D, 0x40, 0x00 }, /* 0x69 i */
	{ 0x20, 0x40, 0x44, 0x3D, 0x00 }, /* 0x6A j */
	{ 0x7F, 0x10, 0x28, 0x44, 0x00 }, /* 0x6B k */
	{ 0x00, 0x41, 0x7F, 0x40, 0x00 }, /* 0x6C l */
	{ 0x7C, 0x04, 0x18, 0x04, 0x78 }, /* 0x6D m */
	{ 0x7C, 0x08, 0x04, 0x04, 0x78 }, /* 0x6E n */
	{ 0x38, 0x44, 0x44, 0x44, 0x38 }, /* 0x6F o */
	{ 0x7C, 0x14, 0x14, 0x14, 0x08 }, /* 0x70 p */
	{ 0x08, 0x14, 0x14, 0x18, 0x7C }, /* 0x71 q */
	{ 0x7C, 0x08, 0x04, 0x04, 0x08 }, /* 0x72 r */
	{ 0x48, 0x54, 0x54, 0x54, 0x20 }, /* 0x73 s */
	{ 0x04, 0x3F, 0x44, 0x40, 0x20 }, /* 0x74 t */
	{ 0x3C, 0x40, 0x40, 0x20, 0x7C }, /* 0x75 u */
	{ 0x1C, 0x20, 0x40, 0x20, 0x1C }, /* 0x76 v */
	{ 0x3C, 0x40, 0x30, 0x40, 0x3C }, /* 0x77 w */
	{ 0x44, 0x28, 0x10, 0x28, 0x44 }, /* 0x78 x */
	{ 0x0C, 0x50, 0x50, 0x50, 0x3C }, /* 0x79 y */
	{ 0x44, 0x64, 0x54, 0x4C, 0x44 }, /* 0x7A z */
	{ 0x00, 0x08, 0x36, 0x41, 0x00 }, /* 0x7B { */
	{ 0x00, 0x00, 0x7F, 0x00, 0x00 }, /* 0x7C | */
	{ 0x00, 0x41, 0x36, 0x08, 0x00 }, /* 0x7D } */
	{ 0x10, 0x08, 0x08, 0x10, 0x08 }, /* 0x7E ~ */
	{ 0x78, 0x46, 0x41, 0x46, 0x78 }, /* 0x7F DEL */
};

/* ==========================================================================
 * Constructor / I2CSPIDriver boilerplate
 * ========================================================================== */

SSD1306::SSD1306(const I2CSPIDriverConfig &config) :
	I2C(config),
	I2CSPIDriver(config)
{
}

int
SSD1306::probe()
{
	/* Send a NOP command (0xE3) — ACK means device is present */
	const uint8_t nop = 0xE3;
	return sendCommand(&nop, 1);
}

int
SSD1306::init()
{
	int ret = I2C::init();	/* also calls probe() */

	if (ret != OK) {
		PX4_DEBUG("SSD1306 not found on I2C bus");
		return ret;
	}

	ret = initDisplay();

	if (ret != OK) {
		PX4_ERR("SSD1306 init sequence failed");
		return ret;
	}

	clearDisplay();
	updateDisplay();	/* show initial state immediately */
	ScheduleNow();
	return OK;
}

/* ==========================================================================
 * I2C transfer helpers
 * Control byte 0x00 = command stream
 * Control byte 0x40 = data  stream
 * ========================================================================== */

int
SSD1306::sendCommand(const uint8_t *cmds, size_t len)
{
	if (len == 0 || len > 31) {
		return PX4_ERROR;
	}

	uint8_t buf[32];
	buf[0] = 0x00;		/* control byte: command */
	memcpy(&buf[1], cmds, len);
	return transfer(buf, len + 1, nullptr, 0);
}

int
SSD1306::sendData(const uint8_t *data, size_t len)
{
	if (len == 0 || len > SSD1306_DISPLAY_WIDTH) {
		return PX4_ERROR;
	}

	/* SSD1306_DISPLAY_WIDTH + 1 control byte */
	uint8_t buf[SSD1306_DISPLAY_WIDTH + 1];
	buf[0] = 0x40;		/* control byte: data */
	memcpy(&buf[1], data, len);
	return transfer(buf, len + 1, nullptr, 0);
}

/* ==========================================================================
 * Display operations
 * ========================================================================== */

int
SSD1306::initDisplay()
{
	/* The init sequence is >31 bytes so send it in two chunks */
	static const uint8_t part1[] = {
		0xAE,		/* display off */
		0x20, 0x02,	/* page addressing mode (required for 0xB0|page commands) */
		0xB0,		/* page start address = 0 */
		0xC8,		/* COM scan remapped */
		0x00,		/* lower col */
		0x10,		/* upper col */
		0x40,		/* start line */
		0x81, 0x7F,	/* contrast */
		0xA1,		/* segment remap */
		0xA6,		/* normal display */
		0xA8, 0x3F,	/* multiplex 64 */
		0xA4,		/* follow RAM */
		0xD3, 0x00,	/* offset 0 */
	};
	static const uint8_t part2[] = {
		0xD5, 0x80,	/* clock */
		0xD9, 0xF1,	/* precharge */
		0xDA, 0x12,	/* COM pins */
		0xDB, 0x40,	/* VCOMH */
		0x8D, 0x14,	/* charge pump on */
		0xAF,		/* display on */
	};

	int ret = sendCommand(part1, sizeof(part1));

	if (ret != OK) { return ret; }

	return sendCommand(part2, sizeof(part2));
}

void
SSD1306::clearDisplay()
{
	uint8_t zeros[SSD1306_DISPLAY_WIDTH];
	memset(zeros, 0, sizeof(zeros));

	for (uint8_t page = 0; page < SSD1306_DISPLAY_PAGES; page++) {
		uint8_t page_cmds[3] = {
			(uint8_t)(0xB0 | page),	/* set page */
			0x00,			/* lower column = 0 */
			0x10,			/* upper column = 0 */
		};
		sendCommand(page_cmds, sizeof(page_cmds));
		sendData(zeros, sizeof(zeros));
	}
}

void
SSD1306::drawText(uint8_t col, uint8_t page, const char *str)
{
	if (str == nullptr || page >= SSD1306_DISPLAY_PAGES) {
		return;
	}

	uint8_t pixel_col = col * 6u;

	if (pixel_col >= SSD1306_DISPLAY_WIDTH) {
		return;
	}

	/* Set page and starting column address */
	uint8_t addr_cmds[3] = {
		(uint8_t)(0xB0 | page),
		(uint8_t)(0x00 | (pixel_col & 0x0Fu)),
		(uint8_t)(0x10 | (pixel_col >> 4)),
	};
	sendCommand(addr_cmds, sizeof(addr_cmds));

	/* Build character data buffer for the whole string */
	uint8_t data[SSD1306_DISPLAY_WIDTH];
	size_t len = 0;
	const size_t max_len = (size_t)(SSD1306_DISPLAY_WIDTH - pixel_col);

	while (*str != '\0' && len + 6u <= max_len) {
		uint8_t c = (uint8_t)(*str++);

		if (c < 0x20u || c > 0x7Fu) {
			c = 0x20u;	/* replace non-printable with space */
		}

		memcpy(&data[len], font5x8[c - 0x20u], 5);
		len += 5;
		data[len++] = 0x00;	/* 1-pixel column spacer */
	}

	if (len > 0) {
		sendData(data, len);
	}
}

/* ==========================================================================
 * nav_state → display string
 * ========================================================================== */

const char *
SSD1306::nav_state_name(uint8_t state)
{
	switch (state) {
	case 0:  return "MANUAL";
	case 1:  return "ALTITUDE";
	case 2:  return "POSITION";
	case 3:  return "MISSION";
	case 4:  return "LOITER";
	case 5:  return "RTL";
	case 10: return "ACRO";
	case 14: return "OFFBOARD";
	case 15: return "STABILIZED";
	case 17: return "TAKEOFF";
	case 18: return "LAND";
	case 21: return "ORBIT";
	default: return "UNKNOWN";
	}
}

/* ==========================================================================
 * Screen layout (128×64, 8 pages of 8px each)
 *
 *  Page 0 : "MODE:"
 *  Page 1 : nav_state name  (e.g. "STABILIZED")
 *  Page 2 : blank
 *  Page 3 : "--------------------"  separator
 *  Page 4 : blank
 *  Page 5 : "ARMED" / "DISARMED"
 *  Page 6 : blank
 *  Page 7 : "!FAILSAFE!"  (only when active)
 * ========================================================================== */

void
SSD1306::updateDisplay()
{
	clearDisplay();

	/* Row 0: mode label */
	drawText(0, 0, "MODE:");

	/* Row 1: flight mode name */
	drawText(0, 1, nav_state_name(_last_nav_state));

	/* Row 3: separator */
	drawText(0, 3, "--------------------");

	/* Row 5: arming status */
	if (_last_arming_state == vehicle_status_s::ARMING_STATE_ARMED) {
		drawText(0, 5, "ARMED");

	} else {
		drawText(0, 5, "DISARMED");
	}

	/* Row 7: failsafe indicator */
	if (_last_failsafe) {
		drawText(0, 7, "!FAILSAFE!");
	}
}

/* ==========================================================================
 * Scheduled work
 * ========================================================================== */

void
SSD1306::RunImpl()
{
	vehicle_status_s status{};

	if (_vehicle_status_sub.copy(&status)) {
		bool changed = (_last_nav_state   != status.nav_state)
			       || (_last_arming_state != status.arming_state)
			       || (_last_failsafe     != status.failsafe);

		if (changed) {
			_last_nav_state   = status.nav_state;
			_last_arming_state = status.arming_state;
			_last_failsafe    = status.failsafe;
			updateDisplay();
		}
	}

	ScheduleDelayed(SSD1306_UPDATE_INTERVAL);
}
