/*
 * Copyright 2018 Google LLC
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but without any warranty; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#ifndef __DRIVERS_NET_R8152_H__
#define __DRIVERS_NET_R8152_H__

#include <stddef.h>

#include "drivers/bus/usb/usb.h"
#include "drivers/net/usb_eth.h"

static const uint16_t Rtl8152ReqtRead = 0xc0;
static const uint16_t Rtl8152ReqtWrite = 0x40;

static const uint16_t Rtl8152ReqGetRegs = 0x05;
static const uint16_t Rtl8152ReqSetRegs = 0x05;

static const uint16_t ByteEnDword = 0xff;
static const uint16_t ByteEnWord = 0x33;
static const uint16_t ByteEnByte = 0x11;
static const uint16_t ByteEnStartMask = 0x0f;
static const uint16_t ByteEnEndMask = 0xf0;

enum {
	RtlVersionUnknown = 0,
	RtlVersion01,
	RtlVersion02,
	RtlVersion03,
	RtlVersion04,
	RtlVersion05,
	RtlVersion06,
	RtlVersion07,
	RtlVersion08,
	RtlVersion09,
	RtlVersion10,
	RtlVersion11,
	RtlVersion12,
	RtlVersion13,
	RtlVersion14,
	RtlVersion15,
};

static const uint16_t VersionMask = 0x7cf0;

enum {
	PlaIdr = 0xc000,
	PlaRcr = 0xc010,
	PlaRms = 0xc016,
	PlaRxfifoCtrl0 = 0xc0a0,
	PlaRxfifoCtrl1 = 0xc0a4,
	PlaRxfifoCtrl2 = 0xc0a8,
	PlaDmyReg0 = 0xc0b0,
	PlaFmc = 0xc0b4,
	PlaTeredoCfg = 0xc0bc,
	PlaMar = 0xcd00,
	PlaTeredoTimer = 0xd2cc,
	PlaRealwowTimer = 0xd2e8,
	PlaLedFeature = 0xdd92,
	PlaBootCtrl = 0xe004,
	PlaGphyIntrImr = 0xe022,
	PlaEeeCr = 0xe040,
	PlaEeepCr = 0xe080,
	PlaMacPwrCtrl = 0xe0c0,
	PlaMacPwrCtrl2 = 0xe0ca,
	PlaMacPwrCtrl3 = 0xe0cc,
	PlaMacPwrCtrl4 = 0xe0ce,
	PlaWdt6Ctrl = 0xe428,
	PlaTcr0 = 0xe610,
	PlaTxfifoCtrl = 0xe618,
	PlaRsttally = 0xe800,
	PlaCr = 0xe813,
	PlaCrwecr = 0xe81c,
	PlaConfig34 = 0xe820,
	PlaPhyPwr = 0xe84c,
	PlaOobCtl = 0xe84f,
	PlaMisc1 = 0xe85a,
	PlaOcpGphyBase = 0xe86c,
	PlaSffSts7 = 0xe8de,
};

/* PlaRcr */
enum {
	RcrAap = 0x00000001,
	RcrApm = 0x00000002,
	RcrAm = 0x00000004,
	RcrAb = 0x00000008,
	RcrAcptAll = RcrAap | RcrApm | RcrAm | RcrAb,
};

/* PlaRxfifoCtrl0 */
enum {
	RxfifoThr1Normal = 0x00080002,
};

/* PlaRxfifoCtrl1 */
enum {
	RxfifoThr2Full = 0x00000060,
	RxfifoThr2High = 0x00000038,
};

/* PlaRxfifoCtrl2 */
enum {
	RxfifoThr3Full = 0x00000078,
	RxfifoThr3High = 0x00000048,
};

/* PlaTeredoCfg */
enum {
	TeredoSel = 0x8000,
	TeredoRsEventMask = 0x00fe,
	OobTeredoEn = 0x0001,
};

/* PlaDmyReg0 */
static const uint8_t EcmAldps = 0x02;

/* PlaFmc */
static const uint16_t FmcFcrMcuEn = 0x0001;

/* PlaLedFeature */
static const uint16_t LedModeMask = 0x0700;

/* PlaBootCtrl */
static const uint16_t AutoloadDone = 0x0002;

/* PlaGphyIntrImr */
enum {
	GphyStsMsk = 0x0001,
	SpeedDownMsk = 0x0002,
	SpdwnRxdvMsk = 0x0004,
	SpdwnLinkchgMsk = 0x0008,
};

/* PlaEeeCr */
enum {
	EeeRxEn = 0x0001,
	EeeTxEn = 0x0002
};

/* PlaEeepCr */
enum {
	EeepCrEeepTx = 0x0002,
};

/* PlaMacPwrCtrl */
enum {
	D3ClkGatedEn = 0x00004000,
	McuClkRatio = 0x07010f07,
	McuClkRatioMask = 0x0f0f0f0f,
};

/* PlaWdt6Ctrl */
enum {
	Wdt6SetMode = 0x0010,
};

/* PlaTcr0 */
enum {
	Tcr0AutoFifo = 0x0080,
};

/* PlaTxfifoCtrl */
enum {
	TxfifoThrNormal2 = 0x01000008,
};

/* PlaRsttally */
static const uint16_t TallyReset = 0x0001;

/* PlaCr */
enum {
	CrRst = 0x10,
	CrRe = 0x08,
	CrTe = 0x04
};

/* PlaCrwecr */
enum {
	CrwecrNormal = 0x00,
	CrwecrConfig = 0xc0
};

/* PlaConfig34 */
enum {
	LinkOffWakeEn = 0x0008
};

/* PlaPhyPwr */
enum {
	Tx10mIdleEn = 0x0080,
	PfmPwmSwitch = 0x0040
};

/* PlaOobCtl */
enum {
	NowIsOob = 0x80,
	LinkListReady = 0x02,
};

/* PlaMisc1 */
static const uint16_t RxdyGatedEn = 0x0008;

/* PlaRcr */
enum {
	SlotEn = 0x0800,
};

static const uint16_t PlaRcr1 = 0xc012;
static const uint16_t PlaCpcr = 0xe854;
static const uint16_t PlaPolarGpioCtrl = 0xdc6a;
static const uint16_t PlaGphyCtrl = 0xd3ae;

/* PlaCpcr */
enum {
	FlowCtrlEn = 0x0001,
	CpcrRxVlan = 0x0040,
};

/* PlaPolarGpioCtrl */
static const uint16_t DackDetEn = 0x8000;

/* PlaGphyCtrl */
static const uint16_t GphyFlash = 0x0008;

/* PlaSffSts7 */
enum {
	ReInitLl = 0x8000,
	McuBornEn = 0x4000,
};

enum {
	UsbCsrDummy1 = 0xb464,
	UsbCsrDummy2 = 0xb466,
	UsbConnectTimer = 0xcbf8,
	UsbMscTimer = 0xcbfc,
	UsbBurstSize = 0xcfc0,
	UsbMisc2 = 0xcfff,
	UsbUsbCtrl = 0xd406,
	UsbTxAgg = 0xd40a,
	UsbRxBufTh = 0xd40c,
	UsbLpmCtrl = 0xd41a,
	UsbRxAggTimeout = 0xd42c,
	UsbRxAggSize = 0xd42e,
	UsbPmCtrlStatus = 0xd432,
	UsbExtraRxAgg = 0xd432,
	UsbTxDma = 0xd434,
	UsbUptRxDmaOwn = 0xd437,
	UsbBmuReset = 0xd4b0,
	UsbPowerCut = 0xd80a,
	UsbMisc0 = 0xd81a,
	UsbAfeCtrl2 = 0xd824,
	UsbUpsFlags = 0xd848,
	UsbWdt11Ctrl = 0xe43c,
	UsbEcmOp = 0xd26b,
	UsbSpeedOption = 0xd32a,
	UsbEcmOption = 0xcfee,
	UsbU2p3Ctrl = 0xb460,
	UsbFcTimer = 0xd340,
	UsbFwCtrl = 0xd334,
	UsbFwTask = 0xd4e8,
	UsbGphyCtrl = 0xd284,
	UsbLpmConfig = 0xcfd8,
	UsbUpsCtrl = 0xd800
};

/* UsbCsrDummy1 */
static const uint8_t DynamicBurst = 0x01;

/* UsbCsrDummy2 */
static const uint8_t Ep4FullFc = 0x01;

/* UsbMisc2 */
enum {
	NoUps = 0x80,
	ForcePwrDown = 0x01
};

/* UsbUsbCtrl */
enum {
	RxAggDisable = 0x0010,
	RxZeroEn = 0x0080
};

/* UsbTxAgg */
enum {
	TxAggMaxThreshold = 0x03,
};

/* UsbRxBufTh */
enum {
	RxThrHigh = 0x7a120180,
};

/* UsbPmCtrlStatus */
enum {
	ResumeIndicate = 0x0001,
};

/* UsbTxDma */
enum {
	TestModeDisable = 0x00000001,
	TxSizeAdjust1 = 0x00000100,
};

/* UsbUpsCtrl */
enum {
	PowerCut = 0x0100,
};

/* UsbLpmCtrl */
static const uint8_t FifoEmpty1fb = 0x30;
static const uint8_t LpmTimer500us = 0x0c;
static const uint8_t RokExitLpm = 0x02;

/* UsbUptRxDmaOwn */
enum {
	OwnUpdate = 0x01,
	OwnClear = 0x02,
};

/* UsbBmuReset */
enum {
	BmuResetEpIn = 0x01,
	BmuResetEpOut = 0x02,
};

/* UsbPowerCut */
enum {
	PwrEn = 0x0001,
	Phase2En = 0x0008,
	UpsEn = 1 << 4,
	UpsPrewake = 1 << 5
};

/* UsbMisc0 */
static const uint16_t PcutStatus = 0x0001;

/* UsbAfeCtrl2 */
static const uint16_t SenValMask = 0xf800;
static const uint16_t SenValNormal = 0xa000;
static const uint16_t SelRxidle = 0x0100;

/* UsbUpsFlags */
enum {
	UpsFlagsEnEee = 1 << 20
};

/* UsbWdt11Ctrl */
static const uint16_t Timer11En = 0x0001;

/* UsbEcmOp */
static const uint8_t EnAllSpeed = 0x01;

/* UsbSpeedOption */
enum {
	RgPwrdnEn = 0x0040,
	AllSpeedOff = 0x0020,
};

/* UsbEcmOption */
static const uint16_t BypassMacReset = 0x0004;

/* UsbU2p3Ctrl */
enum {
	RxDetect8 = 0x0008,
	U2p3En = 0x0001,
};

/* UsbFwCtrl */
enum {
	AutoSpeedup = 0x0100,
	FlowCtrlPatch2 = 0x0004,
};

/* UsbFwTask */
static const uint16_t FcPatchTask = 0x0001;

/* UsbFcTimer */
static const uint16_t CtrlTimerEn = 0x8000;

/* UsbGphyCtrl */
enum {
	BypassFlash = 0x0004,
	GphyPatchDone = 0x0010,
};

/* UsbLpmConfig */
static const uint16_t LpmU1u2En = 0x0001;

enum {
	McuTypeUsb = 0x0000,
	McuTypePla = 0x0100
};

enum {
	OcpAldpsConfig = 0x2010,
	OcpEeeConfig1 = 0x2080,
	OcpEeeConfig2 = 0x2092,
	OcpEeeConfig3 = 0x2094,
	OcpBaseMii = 0xa400,
	OcpEeeAr = 0xa41a,
	OcpEeeData = 0xa41c,
	OcpPhyStatus = 0xa420,
	OcpNctlCfg = 0xa42c,
	OcpPowerCfg = 0xa430,
	OcpEeeCfg = 0xa432,
	OcpSramAddr = 0xa436,
	OcpSramData = 0xa438,
	OcpDownSpeed = 0xa442,
	OcpEeeAdv = 0xa5d0,
	OcpAdcCfg = 0xbc06,
	Ocp10Gbtctl = 0xa5d4
};

/* OcpAldpsConfig */
enum {
	Enpwrsave = 0x8000,
	Enpdnps = 0x0200,
	Linkena = 0x0100,
	DisSdsave = 0x0010,
};

/* OcpEeeConfig1 */
enum {
	Eee10Cap = 0x2000,
	EeeNwayEn = 0x1000,
	TxQuietEn = 0x0200,
	RxQuietEn = 0x0100,
	SdRiseTimeMask = 0x0070,
	SdRiseTime7 = 7 << 4,
};

/* OcpEeeConfig2 */
enum {
	RgDacquietEn = 0x0400,
	RgLdvquietEn = 0x0200,
};

/* OcpEeeConfig3 */
enum {
	FastSnrMask = 0xff80,
	FastSnr511 = 0xff80,
};

/* OcpEeeAr / MMD */
enum {
	FunAddr = 0x0000,
	FunData = 0x4000,
	MdioMmdAn = 7,
	MdioAnEeeAdv = 60,
};

/* OcpPhyStatus */
enum {
	PhyStatExtInit = 0x2,
	PhyStatLanOn = 0x3,
	PhyStatPwrdn = 0x5
};

enum {
	PgaReturnEn = 1 << 1
};

/* OcpPowerCfg */
enum {
	EeeClkdivEn = 0x8000,
	En10mPlloff = 0x0001,
	EnAldps = 0x0001,
};

/* OcpEeeCfg */
enum {
	CtapShortEn = 0x0040,
	Eee10En = 0x0010
};

/* OcpDownSpeed */
enum {
	En10mBgoff = 0x0080
};

/* OcpAdcCfg */
enum {
	AdcCfgCkadselL = 0x0100,
	AdcCfgAdcEn = 0x0080,
	AdcCfgEnEmiL = 0x0040
};

static const uint16_t OcpIntrEn = 0xa424;

/* OcpIntrEn */
enum {
	IntrSpeedForce = 0x0002,
};

enum {
	SramLpfCfg = 0x8012,
	Sram10mAmp1 = 0x8080,
	Sram10mAmp2 = 0x8082,
	SramImpedance = 0x8084
};

#define RX_PKT_SIZE		1518
#define R8152_RX_BUF_SIZE	(16 * 1024)

/*
 * RTL8153/RTL8153B share a 32 KiB SRAM FIFO between RX and TX. Keep the TCP
 * receive window below that limit (accounting for per-frame protocol headers,
 * rx_desc, and alignment overhead) so RX bursts during polling pauses cannot
 * starve TX credits and deadlock Bulk OUT behind Bulk IN.
 */
#define R8152_RECV_WINDOW	16384

typedef struct R8152Dev {
	NetDevice net_dev;
	endpoint_t *bulk_in;
	endpoint_t *bulk_out;
	uip_eth_addr mac_addr;
	uint8_t version;
	uint16_t ocp_base;
} R8152Dev;

#endif /* __DRIVERS_NET_R8152_H__ */
