// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright 2025 Google LLC.
 */

#ifndef __DRIVERS_SOUND_SNDW_COMMON_H__
#define __DRIVERS_SOUND_SNDW_COMMON_H__

#include "drivers/bus/soundwire/soundwire.h"
#include "drivers/sound/sound.h"

typedef struct {
	SoundOps ops;
	SndwOps *sndw;
	uint32_t device_index;
	uint32_t beep_duration;
	void *sndw_linkaddr;
	uint32_t sndw_endpointdev;
	uint8_t sndw_active;
	uint8_t pending_second_beep;
	uint64_t last_beep_end_us;
} SoundDevice_sndw;

#endif
