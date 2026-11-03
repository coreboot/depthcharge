// SPDX-License-Identifier: GPL-2.0

#include <libpayload.h>

#include "base/fw_config.h"
#include "board/ocelot/include/variant.h"
#include "drivers/bus/soundwire/cavs_2_5-sndwregs.h"
#include "drivers/soc/pantherlake.h"
#include "drivers/sound/intel_audio_setup.h"

int gsc_irq_status(void)
{
	return pantherlake_get_gpe(GPE0_DW2_14); /* GPP_E14 */
}

const struct audio_config *variant_probe_audio_config(void)
{
	static const struct audio_config config = {
		.bus = {
			.type = AUDIO_SNDW,
			.sndw.link = AUDIO_SNDW_LINK3,
		},
		.codec = {
			.type = AUDIO_RT721,
		},
	};

	if (!fw_config_is_provisioned()) {
		printf("FW_CONFIG is not provisioned, skipping audio\n");
		return NULL;
	}

	if (!CONFIG(DRIVER_SOUND_RT721_SNDW) ||
	    !fw_config_probe(FW_CONFIG(AUDIO_CODEC, AUDIO_CODEC_ALC721))) {
		printf("No matching audio configuration\n");
		return NULL;
	}

	return &config;
}
