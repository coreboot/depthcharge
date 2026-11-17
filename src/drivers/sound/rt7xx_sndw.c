// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright 2025 Google LLC.
 */
#include <libpayload.h>
#include "drivers/sound/intel_audio_setup.h"
#include "drivers/sound/rt7xx_sndw.h"

#define RT7XX_BEEP_PAIR_WINDOW_US 700000

/* rt712 codec ID */
const sndw_codec_id rt712_id = {
	.codec = {
		.version   = 0x30,
		.mfgid1    = 0x02,
		.mfgid2    = 0x5d,
		.partid1   = 0x07,
		.partid2   = 0x12,
		.sndwclass = 0x1,
	}
};

/* rt721 codec ID */
const sndw_codec_id rt721_id = {
	.codec = {
		.version   = 0x30,
		.mfgid1    = 0x02,
		.mfgid2    = 0x5d,
		.partid1   = 0x07,
		.partid2   = 0x21,
		.sndwclass = 0x1,
	}
};

/* rt722 codec ID */
const sndw_codec_id rt722_id = {
	.codec = {
		.version   = 0x30,
		.mfgid1    = 0x02,
		.mfgid2    = 0x5d,
		.partid1   = 0x07,
		.partid2   = 0x22,
		.sndwclass = 0x1,
	}
};

/*
 * Soundwire messages for programming the ALC721 codec registers to generate
 * boot beep via Tone generator.
 */
static const sndw_cmd alc721_addr_page1_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_SCP_ADDRPAGE1,
		.regdata = RT721_SCP_ADDRPAGE1_FUNC4_CONFIG,
};

static const sndw_cmd alc721_addr_page2_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_SCP_ADDRPAGE2,
		.regdata = RT721_SCP_ADDRPAGE2_TONE_GENERATOR_CONTROL,
};

static const sndw_cmd alc721_beep_on_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_TONE_GENERATOR,
		.regdata = RT721_TONE_GENERATOR_ENABLE,
};

static const sndw_cmd alc721_beep_off_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_TONE_GENERATOR,
		.regdata = RT721_TONE_GENERATOR_DISABLE,
};

/* Select the speaker gain control page (SCP_ADDRPAGE2 = 0x30). */
static const sndw_cmd alc721_spk_gain_page2_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_SCP_ADDRPAGE2,
		.regdata = RT721_SCP_ADDRPAGE2_SPEAKER_GAIN_CONTROL,
};

/* Speaker channel 1 gain (0x9081 = 12dB). */
static const sndw_cmd alc721_spk_gain_ch1_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_SPK_GAIN_CH1,
		.regdata = RT721_SPK_GAIN_DB,
};

/* Speaker channel 2 gain (0x9082 = 12dB). */
static const sndw_cmd alc721_spk_gain_ch2_cmd = {
		.cmdtype = cmd_write,
		.regaddr = RT721_SPK_GAIN_CH2,
		.regdata = RT721_SPK_GAIN_DB,
};

/*
 * sndw_beep - Function program the registers to turn on the tone generator
 * in the codec.
 * sndw - Pointer to the Soundwire ops.
 * sndwlinkaddr - Soundwire controller link address.
 * sndwendpointdev - Endpoint device number for the codec.
 */
static int sndw_beep(SndwOps *sndw, void *sndwlinkaddr, uint32_t sndwendpointdev,
		    uint32_t beep_duration)
{
	printf("%s start\n", __func__);

	/* Send the cmd to write to scp address page 1 register to access function 4*/
	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_addr_page1_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the scp addr page1 command.\n");
		return -1;
	}

	/* Set speaker channel gains per vendor timing:
	 * write 0x0048 0x82 / write 0x0049 0x30 / write 0x9081 0x17
	 * write 0x0048 0x82 / write 0x0049 0x30 / write 0x9082 0x17
	 */
	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_spk_gain_page2_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the spk gain page2 command.\n");
		return -1;
	}

	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_spk_gain_ch1_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to set speaker CH1 gain.\n");
		return -1;
	}

	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_addr_page1_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the scp addr page1 command.\n");
		return -1;
	}

	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_spk_gain_page2_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the spk gain page2 command.\n");
		return -1;
	}

	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_spk_gain_ch2_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to set speaker CH2 gain.\n");
		return -1;
	}

	/* Send the cmd to write to scp address page 2 register to access the tone generator */
	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_addr_page2_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the scp addr page2 command.\n");
		return -1;
	}
	/* Send the cmd to enable the tone generator */
	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_beep_on_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the beep ON command.\n");
		return -1;
	}
	/* Beep duration */
	mdelay(beep_duration);
	/* Send the cmd to disable the tone generator */
	if (sndw->sndw_sendwack(sndwlinkaddr, alc721_beep_off_cmd,
				sndwendpointdev, NULL)) {
		printf("Failed to send the beep OFF command.\n");
		return -1;
	}

	printf("%s end\n", __func__);
	return 0;
}

static int rt7xx_codec_present(sndw_codec_info *info)
{
	if (audio_compare_codec_id(info, &rt712_id))
		return 0;
	else if (audio_compare_codec_id(info, &rt721_id))
		return 0;
	else if (audio_compare_codec_id(info, &rt722_id))
		return 0;

	return -1;
}

static void rt7xxsndw_disable_codec(SoundDevice_sndw *codec)
{
	if (!codec->sndw_active)
		return;

	if (codec->sndw->sndw_disable(codec->sndw))
		printf("Failed to reset the DSP.\n");

	codec->sndw_active = 0;
	codec->pending_second_beep = 0;
}

static int rt7xxsndw_enable_codec(SoundDevice_sndw *codec)
{
	sndw_codec_info codecinfo;

	if (codec->sndw->sndw_enable(codec->sndw, &codecinfo)) {
		printf("Failed to enable the soundwire codec.\n");
		return -1;
	}

	if (rt7xx_codec_present(&codecinfo) < 0) {
		printf("Codecs don't match\n");
		for (int j = 0; j < SNDW_DEV_ID_NUM; j++)
			printf(" 0x%x", codecinfo.codecid.id[j]);
		printf("\n");
		(void)codec->sndw->sndw_disable(codec->sndw);
		return -1;
	}

	codec->sndw_linkaddr = codecinfo.sndwlinkaddr;
	codec->sndw_endpointdev = codecinfo.deviceindex;
	codec->sndw_active = 1;
	return 0;
}

/*
 * rt7xxsndw_beep - Function involves enabling of the codec, generate the beep via
 * tone generator and then resets the DSP.
 */
static int rt7xxsndw_beep(SoundOps *me, uint32_t msec, uint32_t frequency)
{
	SoundDevice_sndw *codec = container_of(me, SoundDevice_sndw, ops);
	uint64_t now_us;
	int second_beep_in_pair = 0;

	(void)msec;
	(void)frequency;

	now_us = timer_us(0);

	/*
	 * If we kept the codec alive waiting for a second beep but the window
	 * expired, close that stale session before proceeding.
	 */
	if (codec->sndw_active &&
	    codec->pending_second_beep &&
	    now_us > codec->last_beep_end_us + RT7XX_BEEP_PAIR_WINDOW_US) {
		rt7xxsndw_disable_codec(codec);
	}

	if (codec->sndw_active &&
	    codec->pending_second_beep &&
	    now_us <= codec->last_beep_end_us + RT7XX_BEEP_PAIR_WINDOW_US) {
		second_beep_in_pair = 1;
	}

	if (!codec->sndw_active && rt7xxsndw_enable_codec(codec))
		return -1;

	/* Insert a gap before the second beep in a two-beep sequence. */
	if (second_beep_in_pair)
		mdelay(250);

	if (sndw_beep(codec->sndw, codec->sndw_linkaddr, codec->sndw_endpointdev,
		      codec->beep_duration)) {
		printf("Failed to generate the boot beep.\n");
		rt7xxsndw_disable_codec(codec);
		return -1;
	}

	codec->last_beep_end_us = timer_us(0);

	if (second_beep_in_pair) {
		/* Done with the expected two-beep sequence. */
		rt7xxsndw_disable_codec(codec);
	} else {
		/* Keep SoundWire alive briefly for the second BIOS beep. */
		codec->pending_second_beep = 1;
	}

	printf("Generated rt7xxsndw boot beep\n");
	return 0;
}
/*
 * new_rt7xx_sndw - new structure for Soundwire rt7xx codec.
 * sndw - Pointer to the Soundwire ops.
 */
SoundDevice_sndw *new_rt7xx_sndw(SndwOps *sndw, uint32_t beep_duration)
{
	SoundDevice_sndw *codec = xzalloc(sizeof(*codec));
	codec->ops.play = &rt7xxsndw_beep;
	codec->sndw = sndw;
	codec->beep_duration = beep_duration;
	codec->sndw_linkaddr = NULL;
	codec->sndw_endpointdev = 0;
	codec->sndw_active = 0;
	codec->pending_second_beep = 0;
	codec->last_beep_end_us = 0;

	return codec;
}
