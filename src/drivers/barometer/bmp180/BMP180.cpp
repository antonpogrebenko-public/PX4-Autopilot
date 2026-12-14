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

#include "BMP180.hpp"

BMP180::BMP180(const I2CSPIDriverConfig &config, bmp180::IBMP180 *interface) :
	I2CSPIDriver(config),
	_interface(interface),
	_sample_perf(perf_alloc(PC_ELAPSED, MODULE_NAME": sample")),
	_measure_perf(perf_alloc(PC_ELAPSED, MODULE_NAME": measure")),
	_comms_errors(perf_alloc(PC_COUNT, MODULE_NAME": comms errors"))
{
}

BMP180::~BMP180()
{
	perf_free(_sample_perf);
	perf_free(_measure_perf);
	perf_free(_comms_errors);

	delete _interface;
}

int
BMP180::init()
{
	// reset sensor
	_interface->set_reg(BMP180_VALUE_RESET, BMP180_ADDR_RESET);
	usleep(10000);

	// check id
	if (_interface->get_reg(BMP180_ADDR_ID) != BMP180_VALUE_ID) {
		PX4_DEBUG("id of your baro is not: 0x%02x", BMP180_VALUE_ID);
		return -EIO;
	}

	// read calibration data
	bmp180::calibration_s *cal = _interface->get_calibration(BMP180_ADDR_CAL);

	if (cal == nullptr) {
		PX4_DEBUG("failed to read calibration data");
		return -EIO;
	}

	// BMP180 calibration data is big-endian, swap bytes
	_cal.ac1 = (int16_t)__builtin_bswap16((uint16_t)cal->ac1);
	_cal.ac2 = (int16_t)__builtin_bswap16((uint16_t)cal->ac2);
	_cal.ac3 = (int16_t)__builtin_bswap16((uint16_t)cal->ac3);
	_cal.ac4 = __builtin_bswap16(cal->ac4);
	_cal.ac5 = __builtin_bswap16(cal->ac5);
	_cal.ac6 = __builtin_bswap16(cal->ac6);
	_cal.b1 = (int16_t)__builtin_bswap16((uint16_t)cal->b1);
	_cal.b2 = (int16_t)__builtin_bswap16((uint16_t)cal->b2);
	_cal.mb = (int16_t)__builtin_bswap16((uint16_t)cal->mb);
	_cal.mc = (int16_t)__builtin_bswap16((uint16_t)cal->mc);
	_cal.md = (int16_t)__builtin_bswap16((uint16_t)cal->md);

	Start();

	return OK;
}

void
BMP180::Start()
{
	_state = State::MEASURE_TEMP;
	ScheduleNow();
}

void
BMP180::RunImpl()
{
	switch (_state) {
	case State::MEASURE_TEMP:
		measure_temperature();
		_state = State::COLLECT_TEMP;
		ScheduleDelayed(BMP180_MT_TEMP);
		break;

	case State::COLLECT_TEMP:
		collect_temperature();
		_state = State::MEASURE_PRESS;
		ScheduleNow();
		break;

	case State::MEASURE_PRESS:
		measure_pressure();
		_state = State::COLLECT_PRESS;
		ScheduleDelayed(BMP180_MT_PRESS_OSS3);
		break;

	case State::COLLECT_PRESS:
		collect_pressure();
		_state = State::MEASURE_TEMP;
		ScheduleNow();
		break;
	}
}

int
BMP180::measure_temperature()
{
	perf_begin(_measure_perf);

	int ret = _interface->set_reg(BMP180_CMD_TEMP, BMP180_ADDR_CTRL);

	if (ret != OK) {
		perf_count(_comms_errors);
		perf_cancel(_measure_perf);
		return -EIO;
	}

	perf_end(_measure_perf);
	return OK;
}

int
BMP180::collect_temperature()
{
	// read 2 bytes of temperature data
	bmp180::data_s *data = _interface->get_data(BMP180_ADDR_DATA_MSB, 2);

	if (data == nullptr) {
		perf_count(_comms_errors);
		return -EIO;
	}

	int32_t ut = ((int32_t)data->msb << 8) | data->lsb;

	// Bosch BMP180 temperature compensation algorithm
	int32_t x1 = ((ut - (int32_t)_cal.ac6) * (int32_t)_cal.ac5) >> 15;
	int32_t x2 = ((int32_t)_cal.mc << 11) / (x1 + (int32_t)_cal.md);
	_b5 = x1 + x2;

	return OK;
}

int
BMP180::measure_pressure()
{
	perf_begin(_measure_perf);

	int ret = _interface->set_reg(BMP180_CMD_PRESS_OSS3, BMP180_ADDR_CTRL);

	if (ret != OK) {
		perf_count(_comms_errors);
		perf_cancel(_measure_perf);
		return -EIO;
	}

	perf_end(_measure_perf);
	return OK;
}

int
BMP180::collect_pressure()
{
	perf_begin(_sample_perf);

	const hrt_abstime timestamp_sample = hrt_absolute_time();

	// read 3 bytes of pressure data
	bmp180::data_s *data = _interface->get_data(BMP180_ADDR_DATA_MSB, 3);

	if (data == nullptr) {
		perf_count(_comms_errors);
		perf_cancel(_sample_perf);
		return -EIO;
	}

	int32_t up = (((int32_t)data->msb << 16) | ((int32_t)data->lsb << 8) | data->xlsb) >> (8 - BMP180_OSS);

	// Bosch BMP180 pressure compensation algorithm (datasheet)
	int32_t b6 = _b5 - 4000;
	int32_t x1 = ((int32_t)_cal.b2 * ((b6 * b6) >> 12)) >> 11;
	int32_t x2 = ((int32_t)_cal.ac2 * b6) >> 11;
	int32_t x3 = x1 + x2;
	int32_t b3 = ((((int32_t)_cal.ac1 * 4 + x3) << BMP180_OSS) + 2) / 4;

	x1 = ((int32_t)_cal.ac3 * b6) >> 13;
	x2 = ((int32_t)_cal.b1 * ((b6 * b6) >> 12)) >> 16;
	x3 = ((x1 + x2) + 2) >> 2;
	uint32_t b4 = ((uint32_t)_cal.ac4 * (uint32_t)(x3 + 32768)) >> 15;
	uint32_t b7 = ((uint32_t)up - b3) * (50000 >> BMP180_OSS);

	int32_t p;

	if (b7 < 0x80000000) {
		p = (int32_t)((b7 * 2) / b4);

	} else {
		p = (int32_t)((b7 / b4) * 2);
	}

	x1 = (p >> 8) * (p >> 8);
	x1 = (x1 * 3038) >> 16;
	x2 = (-7357 * p) >> 16;
	p = p + ((x1 + x2 + 3791) >> 4);

	// Temperature from B5 (in 0.1 degC)
	float T = (float)((_b5 + 8) >> 4) * 0.1f;

	// Pressure in Pa (float)
	float P = (float)p;

	// publish
	sensor_baro_s sensor_baro{};
	sensor_baro.timestamp_sample = timestamp_sample;
	sensor_baro.device_id = _interface->get_device_id();
	sensor_baro.pressure = P;
	sensor_baro.temperature = T;
	sensor_baro.error_count = perf_event_count(_comms_errors);
	sensor_baro.timestamp = hrt_absolute_time();
	_sensor_baro_pub.publish(sensor_baro);

	perf_end(_sample_perf);

	return OK;
}

void
BMP180::print_status()
{
	I2CSPIDriverBase::print_status();
	perf_print_counter(_sample_perf);
	perf_print_counter(_measure_perf);
	perf_print_counter(_comms_errors);
}
