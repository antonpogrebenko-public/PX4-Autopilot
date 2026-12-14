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
 * @file mtd.cpp
 *
 * Ariadne Lite MTD configuration for the FM25V02A-GTR FRAM (32KB) on SPI2
 *
 * The FM25V02A-GTR has 32768 bytes (32KB = 256Kbit).
 *
 * With CONFIG_RAMTRON_EMULATE_SECTOR_SHIFT=5, each sector is 32 bytes.
 * Therefore: nblocks = 32768 / 32 = 1024 blocks
 *
 * Diagnostic note: this board has been observed booting with "mtd status"
 * reporting "MTD driver not started". That is NOT a sizing problem -- 1024
 * blocks fits a 32KB die exactly. px4_mtd_config() fails earlier, in
 * ramtron_attach(): ramtron_initialize() returns NULL when ramtron_readid()
 * cannot match the device against g_ramtron_parts[], and readid reports
 * that only through finfo(), which is compiled out. The retry loop walks
 * 30MHz down to 1MHz before giving up, so a marginal clock is already
 * ruled out. Remaining candidates are an unlisted die ID for the -GTR
 * package, or a dead SPI2 link to the FRAM.
 */

#include <nuttx/config.h>
#include <board_config.h>

#include <nuttx/spi/spi.h>
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/px4_manifest.h>

/* FM25V02A-GTR FRAM on SPI2: 32K X 8 (32768 bytes), emulated as (1024 blocks of 32 bytes) */
static const px4_mft_device_t spi_fram = {
	.bus_type = px4_mft_device_t::SPI,
	.devid    = SPIDEV_FLASH(0)
};

static const px4_mtd_entry_t th3seus_fram = {
	.device = &spi_fram,
	.npart = 1,
	.partd = {
		{
			.type = MTD_PARAMETERS,
			.path = "/fs/mtd_params",
			.nblocks = 1024  /* 32768 / 32 = 1024 blocks for FM25V02A-GTR (32KB) */
		}
	},
};

static const px4_mtd_manifest_t board_mtd_config = {
	.nconfigs   = 1,
	.entries = {
		&th3seus_fram,
	}
};

static const px4_mft_entry_s mtd_mft = {
	.type = MTD,
	.pmft = (void *) &board_mtd_config,
};

static const px4_mft_s mft = {
	.nmft = 1,
	.mfts = {
		&mtd_mft,
	}
};

__BEGIN_DECLS
__EXPORT const px4_mft_s *board_get_manifest(void)
{
	return &mft;
}
__END_DECLS
