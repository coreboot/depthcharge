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

#include <usb/usb.h>

#include "base/init_funcs.h"
#include "drivers/net/mii.h"
#include "drivers/net/r8152.h"
#include "drivers/net/usb_eth.h"
#include "net/net.h"

/*
 * The lower-level utilities
 */

static int read_registers(usbdev_t *dev, uint16_t value, uint16_t index,
			  uint16_t size, void *data)
{
	dev_req_t dev_req;
	dev_req.bmRequestType = Rtl8152ReqtRead;
	dev_req.bRequest = Rtl8152ReqGetRegs;
	dev_req.wValue = value;
	dev_req.wIndex = index;
	dev_req.wLength = size;

	return (dev->controller->control(dev, IN, sizeof(dev_req), &dev_req,
					 size, (uint8_t *)data)
		< 0);
}

static int write_registers(usbdev_t *dev, uint16_t value, uint16_t index,
			   uint16_t size, void *data)
{
	dev_req_t dev_req;
	dev_req.bmRequestType = Rtl8152ReqtWrite;
	dev_req.bRequest = Rtl8152ReqSetRegs;
	dev_req.wValue = value;
	dev_req.wIndex = index;
	dev_req.wLength = size;

	return (dev->controller->control(dev, OUT, sizeof(dev_req), &dev_req,
					 size, (uint8_t *)data)
		< 0);
}

static int ocp_read(usbdev_t *dev, uint16_t index, uint16_t size, void *data,
		    uint16_t type)
{
	uint16_t limit = 64;
	while (size) {
		if (size < limit)
			limit = size;

		if (read_registers(dev, index, type, limit, data))
			return 1;

		index += limit;
		data += limit;
		size -= limit;
	}
	return 0;
}

static int ocp_write(usbdev_t *dev, uint16_t index, uint16_t byteen,
		     uint16_t size, void *data, uint16_t type)
{
	uint16_t limit = 512;
	uint16_t byteen_start, byteen_end;

	byteen_start = byteen & ByteEnStartMask;
	byteen_end = byteen & ByteEnEndMask;

	if (write_registers(dev, index,
			    type | byteen_start | (byteen_start << 4), 4, data))
		return 1;

	index += 4;
	data += 4;
	size -= 4;

	if (size) {
		size -= 4;
		while (size) {
			if (size < limit)
				limit = size;

			if (write_registers(dev, index, type | ByteEnDword,
					    limit, data))
				return 1;

			index += limit;
			data += limit;
			size -= limit;
		}
		if (write_registers(dev, index,
				    type | byteen_end | (byteen_end >> 4), 4,
				    data))
			return 1;
	}
	return 0;
}

static int ocp_read_dword(usbdev_t *dev, uint16_t type, uint16_t index,
			  uint32_t *val)
{
	if (ocp_read(dev, index, sizeof(*val), val, type))
		return 1;
	*val = le32toh(*val);
	return 0;
}

static int ocp_write_dword(usbdev_t *dev, uint16_t type, uint16_t index,
			   uint32_t val)
{
	val = htole32(val);
	return ocp_write(dev, index, ByteEnDword, sizeof(val), &val, type);
}

static int ocp_dword_clrsetbits(usbdev_t *dev, uint16_t type, uint16_t index,
				uint32_t clr_mask, uint32_t set_mask)
{
	uint32_t data;
	if (ocp_read_dword(dev, type, index, &data))
		return 1;
	data = (data & ~clr_mask) | set_mask;
	return ocp_write_dword(dev, type, index, data);
}

static int ocp_dword_setbits(usbdev_t *dev, uint16_t type, uint16_t index,
			     uint32_t set_mask)
{
	return ocp_dword_clrsetbits(dev, type, index, 0, set_mask);
}

static int ocp_dword_clearbits(usbdev_t *dev, uint16_t type, uint16_t index,
			       uint32_t clr_mask)
{
	return ocp_dword_clrsetbits(dev, type, index, clr_mask, 0);
}

static int ocp_read_word(usbdev_t *dev, uint16_t type, uint16_t index,
			 uint16_t *val)
{
	uint32_t data;
	uint8_t shift = index & 2;

	index = ALIGN_DOWN(index, 4);
	if (ocp_read(dev, index, sizeof(data), &data,
		     type | (ByteEnWord << shift)))
		return 1;
	data = le32toh(data);
	data >>= (shift * 8);
	*val = data & 0xffff;

	return 0;
}

static int ocp_write_word(usbdev_t *dev, uint16_t type, uint16_t index,
			  uint16_t val)
{
	uint32_t tmp = val;
	uint8_t shift = index & 2;

	tmp <<= (shift * 8);
	index = ALIGN_DOWN(index, 4);
	tmp = htole32(tmp);

	return ocp_write(dev, index, ByteEnWord << shift, sizeof(tmp), &tmp,
			 type);
}

static int ocp_word_clrsetbits(usbdev_t *dev, uint16_t type, uint16_t index,
			       uint16_t clr_mask, uint16_t set_mask)
{
	uint16_t data;
	if (ocp_read_word(dev, type, index, &data))
		return 1;
	data = (data & ~clr_mask) | set_mask;
	return ocp_write_word(dev, type, index, data);
}

static int ocp_word_setbits(usbdev_t *dev, uint16_t type, uint16_t index,
			    uint16_t set_mask)
{
	return ocp_word_clrsetbits(dev, type, index, 0, set_mask);
}

static int ocp_word_clearbits(usbdev_t *dev, uint16_t type, uint16_t index,
			      uint16_t clr_mask)
{
	return ocp_word_clrsetbits(dev, type, index, clr_mask, 0);
}

static int ocp_read_byte(usbdev_t *dev, uint16_t type, uint16_t index,
			 uint8_t *val)
{
	uint32_t data;
	uint8_t shift = index & 3;

	index = ALIGN_DOWN(index, 4);
	if (ocp_read(dev, index, sizeof(data), &data, type))
		return 1;
	data = le32toh(data);
	data >>= (shift * 8);
	*val = data & 0xff;

	return 0;
}

static int ocp_write_byte(usbdev_t *dev, uint16_t type, uint16_t index,
			  uint8_t val)
{
	uint32_t tmp = val;
	uint8_t shift = index & 3;

	tmp <<= (shift * 8);
	index = ALIGN_DOWN(index, 4);
	tmp = htole32(tmp);

	return ocp_write(dev, index, ByteEnByte << shift, sizeof(tmp), &tmp,
			 type);
}

static int ocp_byte_clrsetbits(usbdev_t *dev, uint16_t type, uint16_t index,
			       uint8_t clr_mask, uint8_t set_mask)
{
	uint8_t data;
	if (ocp_read_byte(dev, type, index, &data))
		return 1;
	data = (data & ~clr_mask) | set_mask;
	return ocp_write_byte(dev, type, index, data);
}

static int ocp_byte_setbits(usbdev_t *dev, uint16_t type, uint16_t index,
			    uint8_t set_mask)
{
	return ocp_byte_clrsetbits(dev, type, index, 0, set_mask);
}

static int ocp_byte_clearbits(usbdev_t *dev, uint16_t type, uint16_t index,
			      uint8_t clr_mask)
{
	return ocp_byte_clrsetbits(dev, type, index, clr_mask, 0);
}

static int ocp_reg_read(R8152Dev *r8152_dev, uint16_t addr, uint16_t *val)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t ocp_base, ocp_index;

	ocp_base = addr & 0xf000;
	if (ocp_base != r8152_dev->ocp_base) {
		if (ocp_write_word(dev, McuTypePla, PlaOcpGphyBase, ocp_base))
			return 1;
		r8152_dev->ocp_base = ocp_base;
	}

	ocp_index = (addr & 0x0fff) | 0xb000;
	return ocp_read_word(dev, McuTypePla, ocp_index, val);
}

static int ocp_reg_write(R8152Dev *r8152_dev, uint16_t addr, uint16_t val)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t ocp_base, ocp_index;

	ocp_base = addr & 0xf000;
	if (ocp_base != r8152_dev->ocp_base) {
		if (ocp_write_word(dev, McuTypePla, PlaOcpGphyBase, ocp_base))
			return 1;
		r8152_dev->ocp_base = ocp_base;
	}

	ocp_index = (addr & 0x0fff) | 0xb000;
	return ocp_write_word(dev, McuTypePla, ocp_index, val);
}

static int ocp_reg_clrsetbits(R8152Dev *r8152_dev, uint16_t addr, uint16_t clr_mask,
			      uint16_t set_mask)
{
	uint16_t data;
	if (ocp_reg_read(r8152_dev, addr, &data))
		return 1;
	data = (data & ~clr_mask) | set_mask;
	return ocp_reg_write(r8152_dev, addr, data);
}

static int ocp_reg_setbits(R8152Dev *r8152_dev, uint16_t addr, uint16_t set_mask)
{
	return ocp_reg_clrsetbits(r8152_dev, addr, 0, set_mask);
}

static int ocp_reg_clearbits(R8152Dev *r8152_dev, uint16_t addr, uint16_t clr_mask)
{
	return ocp_reg_clrsetbits(r8152_dev, addr, clr_mask, 0);
}

static int get_version(usbdev_t *dev, uint8_t *version)
{
	uint32_t ocp_data;

	if (ocp_read_dword(dev, McuTypePla, PlaTcr0, &ocp_data)) {
		printf("Failed to read version.\n");
		return 1;
	}

	ocp_data = (ocp_data >> 16) & VersionMask;

	switch (ocp_data) {
	case 0x4c00:
		*version = RtlVersion01;
		break;
	case 0x4c10:
		*version = RtlVersion02;
		break;
	case 0x5c00:
		*version = RtlVersion03;
		break;
	case 0x5c10:
		*version = RtlVersion04;
		break;
	case 0x5c20:
		*version = RtlVersion05;
		break;
	case 0x5c30:
		*version = RtlVersion06;
		break;
	case 0x4800:
		*version = RtlVersion07;
		break;
	case 0x6000:
		*version = RtlVersion08;
		break;
	case 0x6010:
		*version = RtlVersion09;
		break;
	case 0x6400:
		*version = RtlVersion14;
		break;
	case 0x7410:
		*version = RtlVersion13;
		break;
	default:
		*version = RtlVersionUnknown;
		printf("Unknown version %04x\n", ocp_data);
		return 1;
	}
	printf("Version %d (ocp_data = %04x)\n", *version, ocp_data);
	return 0;
}

static int r8152_mdio_read_priv(R8152Dev *r8152_dev, uint8_t loc, uint16_t *val)
{
	return ocp_reg_read(r8152_dev, OcpBaseMii + loc * 2, val);
}

static int r8152_mdio_write_priv(R8152Dev *r8152_dev, uint8_t loc, uint16_t val)
{
	return ocp_reg_write(r8152_dev, OcpBaseMii + loc * 2, val);
}

static int sram_write(R8152Dev *r8152_dev, uint16_t addr, uint16_t data)
{
	if (ocp_reg_write(r8152_dev, OcpSramAddr, addr))
		return 1;
	if (ocp_reg_write(r8152_dev, OcpSramData, data))
		return 1;
	return 0;
}

static int r8153_wait_autoload_done(usbdev_t *dev)
{
	int i;
	uint16_t data;

	for (i = 0; i < 500; i++) {
		if (ocp_read_word(dev, McuTypePla, PlaBootCtrl, &data))
			return 1;
		if (data & AutoloadDone)
			return 0;
		mdelay(20);
	}

	return 1;
}

static int r8153_wait_for_phy_status(R8152Dev *r8152_dev, uint8_t desired)
{
	int i;
	uint16_t val;

	for (i = 0; i < 500; i++) {
		if (ocp_reg_read(r8152_dev, OcpPhyStatus, &val))
			return 1;
		val &= 0x07;
		if (desired) {
			if (val == desired)
				return 0;
		} else if (val == PhyStatLanOn || val == PhyStatPwrdn
			   || val == PhyStatExtInit) {
			return 0;
		}
		mdelay(20);
	}

	return 1;
}

static int r8153_power_cut_disable(usbdev_t *dev)
{
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbPowerCut, PwrEn | Phase2En))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbMisc0, PcutStatus))
		return 1;

	return 0;
}

static int rtl_tally_reset(usbdev_t *dev)
{
	return ocp_word_setbits(dev, McuTypePla, PlaRsttally, TallyReset);
}

static int r8153_eee_disable(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	if (ocp_word_clearbits(dev, McuTypePla, PlaEeeCr, EeeRxEn | EeeTxEn))
		return 1;

	if (ocp_reg_clearbits(r8152_dev, OcpEeeCfg, Eee10En))
		return 1;

	return 0;
}

static int r8153_hw_phy_cfg(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	if (r8153_eee_disable(r8152_dev))
		return 1;

	if (ocp_reg_write(r8152_dev, OcpEeeAdv, 0))
		return 1;

	if (r8152_dev->version == RtlVersion03) {
		if (ocp_reg_clearbits(r8152_dev, OcpEeeCfg, CtapShortEn))
			return 1;
	}

	if (ocp_reg_setbits(r8152_dev, OcpPowerCfg, EeeClkdivEn))
		return 1;

	if (ocp_reg_setbits(r8152_dev, OcpDownSpeed, En10mBgoff))
		return 1;

	if (ocp_reg_setbits(r8152_dev, OcpPowerCfg, En10mPlloff))
		return 1;

	if (sram_write(r8152_dev, SramImpedance, 0x0b13))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaPhyPwr, PfmPwmSwitch))
		return 1;

	if (sram_write(r8152_dev, SramLpfCfg, 0xf70f))
		return 1;

	if (sram_write(r8152_dev, Sram10mAmp1, 0x00af))
		return 1;
	if (sram_write(r8152_dev, Sram10mAmp2, 0x0208))
		return 1;

	return 0;
}

static int r8153_set_rx_mode(usbdev_t *dev)
{
	uint32_t tmp[2] = { 0xffffffff, 0xffffffff };

	if (ocp_write(dev, PlaMar, ByteEnDword, sizeof(tmp), tmp, McuTypePla))
		return 1;

	if (ocp_dword_setbits(dev, McuTypePla, PlaRcr, RcrAb | RcrApm | RcrAm))
		return 1;

	return 0;
}

static int r8152b_reset_packet_filter(usbdev_t *dev)
{
	if (ocp_word_clearbits(dev, McuTypePla, PlaFmc, FmcFcrMcuEn))
		return 1;
	if (ocp_word_setbits(dev, McuTypePla, PlaFmc, FmcFcrMcuEn))
		return 1;

	return 0;
}

static int r8153b_rx_agg_chg_indicate(usbdev_t *dev)
{
	if (ocp_write_byte(dev, McuTypeUsb, UsbUptRxDmaOwn,
			   OwnUpdate | OwnClear))
		return 1;

	return 0;
}

static int rtl8152_nic_reset(usbdev_t *dev)
{
	int i;

	if (ocp_write_byte(dev, McuTypePla, PlaCr, CrRst))
		return 1;

	for (i = 0; i < 10; i++) {
		uint8_t data;

		if (ocp_read_byte(dev, McuTypePla, PlaCr, &data))
			return 1;
		if (!(data & CrRst))
			break;
		mdelay(10);
	}

	return 0;
}

static int rtl_reset_bmu(usbdev_t *dev)
{
	if (ocp_byte_clearbits(dev, McuTypeUsb, UsbBmuReset,
			       BmuResetEpIn | BmuResetEpOut))
		return 1;
	if (ocp_byte_setbits(dev, McuTypeUsb, UsbBmuReset,
			     BmuResetEpIn | BmuResetEpOut))
		return 1;

	return 0;
}

static int r8153_set_rx_early_timeout(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	switch (r8152_dev->version) {
	case RtlVersion01:
	case RtlVersion02:
	case RtlVersion07:
		return 0;
	case RtlVersion03 ... RtlVersion06:
		/* 85 us */
		if (ocp_write_word(dev, McuTypeUsb, UsbRxAggTimeout, 85000 / 8))
			return 1;
		break;
	case RtlVersion08:
	case RtlVersion09:
	case RtlVersion14:
		/* early timer = 1264ns */
		if (ocp_write_word(dev, McuTypeUsb, UsbRxAggTimeout, 1264 / 8))
			return 1;
		/* extra timer = 15us */
		if (ocp_write_word(dev, McuTypeUsb, UsbExtraRxAgg, 15000 / 8))
			return 1;
		break;
	case RtlVersion13:
		/* early timer = 640ns */
		if (ocp_write_word(dev, McuTypeUsb, UsbRxAggTimeout, 640 / 8))
			return 1;
		/* extra timer = 15us */
		if (ocp_write_word(dev, McuTypeUsb, UsbExtraRxAgg, 15000 / 8))
			return 1;
		break;
	default:
		printf("R8152: None early timeout is set\n");
		break;
	}

	return 0;
}

static int r8153_set_rx_early_size(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint32_t data;

	/* Buffer size - packet size - rx desc size - align */
	data = ETHERNET_MAX_FRAME_SIZE - RX_PKT_SIZE - 32;

	switch (r8152_dev->version) {
	case RtlVersion01:
	case RtlVersion02:
	case RtlVersion07:
		return 0;
	case RtlVersion03 ... RtlVersion06:
		if (ocp_write_word(dev, McuTypeUsb, UsbRxAggSize, data / 4))
			return 1;
		break;
	case RtlVersion08:
	case RtlVersion09:
	case RtlVersion13:
	case RtlVersion14:
		if (ocp_write_word(dev, McuTypeUsb, UsbRxAggSize, data / 8))
			return 1;
		break;
	default:
		printf("R8152: None early size is set\n");
		break;
	}

	return 0;
}

static int rxdy_gated_disable(usbdev_t *dev)
{
	return ocp_word_clearbits(dev, McuTypePla, PlaMisc1, RxdyGatedEn);
}

static int rtl_enable(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	if (r8152b_reset_packet_filter(dev))
		return 1;

	if (ocp_byte_setbits(dev, McuTypePla, PlaCr, CrRe | CrTe))
		return 1;

	switch (r8152_dev->version) {
	case RtlVersion01 ... RtlVersion07:
		break;
	default:
		if (r8153b_rx_agg_chg_indicate(dev))
			return 1;
		break;
	}

	if (rxdy_gated_disable(dev))
		return 1;
	if (r8153_set_rx_mode(dev))
		return 1;

	return 0;
}

static int r8153_mac_clk_speed_disable(usbdev_t *dev)
{
	if (ocp_write_word(dev, McuTypePla, PlaMacPwrCtrl, 0))
		return 1;
	if (ocp_write_word(dev, McuTypePla, PlaMacPwrCtrl2, 0))
		return 1;
	if (ocp_write_word(dev, McuTypePla, PlaMacPwrCtrl3, 0))
		return 1;
	if (ocp_write_word(dev, McuTypePla, PlaMacPwrCtrl4, 0))
		return 1;
	return 0;
}

static int r8153_init_priv(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	if (r8153_wait_autoload_done(dev))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, 0))
		return 1;

	if (r8152_dev->version == RtlVersion03
	    || r8152_dev->version == RtlVersion04
	    || r8152_dev->version == RtlVersion05) {
		if (ocp_reg_write(r8152_dev, OcpAdcCfg,
				  AdcCfgCkadselL | AdcCfgAdcEn | AdcCfgEnEmiL))
			return 1;
	}

	if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &data))
		return 1;
	data &= ~BmcrPowerDown;
	if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, data))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, PhyStatLanOn))
		return 1;

	if (r8152_dev->version == RtlVersion05) {
		if (ocp_byte_clearbits(dev, McuTypePla, PlaDmyReg0, EcmAldps))
			return 1;
	}
	if (r8152_dev->version == RtlVersion05
	    || r8152_dev->version == RtlVersion06) {
		if (ocp_read_word(dev, McuTypeUsb, UsbBurstSize, &data))
			return 1;
		if ((data ? ocp_byte_setbits : ocp_byte_clearbits)(
			    dev, McuTypeUsb, UsbCsrDummy1, DynamicBurst))
			return 1;
	}

	if (ocp_byte_setbits(dev, McuTypeUsb, UsbCsrDummy2, Ep4FullFc))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbWdt11Ctrl, Timer11En))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaLedFeature, LedModeMask))
		return 1;

	if (ocp_write_byte(dev, McuTypeUsb, UsbLpmCtrl,
			   FifoEmpty1fb | RokExitLpm | LpmTimer500us))
		return 1;

	if (ocp_read_word(dev, McuTypeUsb, UsbAfeCtrl2, &data))
		return 1;
	data &= ~SenValMask;
	data |= SenValNormal | SelRxidle;
	if (ocp_write_word(dev, McuTypeUsb, UsbAfeCtrl2, data))
		return 1;

	if (ocp_write_word(dev, McuTypeUsb, UsbConnectTimer, 0x0001))
		return 1;

	if (r8153_power_cut_disable(dev))
		return 1;

	if (r8153_mac_clk_speed_disable(dev))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaMisc1, RxdyGatedEn))
		return 1;

	if (ocp_dword_clearbits(dev, McuTypePla, PlaRcr,
				RcrAb | RcrApm | RcrAm))
		return 1;

	if (rtl8152_nic_reset(dev))
		return 1;

	if (rtl_reset_bmu(dev))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypePla, PlaOobCtl, NowIsOob))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaSffSts7, McuBornEn))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbUsbCtrl,
			       RxAggDisable | RxZeroEn))
		return 1;

	if (rtl_tally_reset(dev))
		return 1;

	if (ocp_write_word(dev, McuTypePla, PlaRms, RX_PKT_SIZE))
		return 1;

	if (r8153_set_rx_early_timeout(r8152_dev))
		return 1;

	if (r8153_set_rx_early_size(r8152_dev))
		return 1;

	if (r8153_hw_phy_cfg(r8152_dev))
		return 1;

	if (rtl_enable(r8152_dev))
		return 1;

	return 0;
}

static int r8153b_power_cut_disable(usbdev_t *dev)
{
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbPowerCut, PwrEn))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbMisc0, PcutStatus))
		return 1;

	return 0;
}

static int r8153b_ups_disable(usbdev_t *dev)
{
	if (ocp_byte_clearbits(dev, McuTypeUsb, UsbPowerCut,
			       UpsEn | UpsPrewake))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypeUsb, UsbMisc2, NoUps | ForcePwrDown))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypeUsb, UsbMisc0, PcutStatus))
		return 1;

	return 0;
}

static int r8153b_queue_wake_disable(usbdev_t *dev)
{
	if (ocp_byte_clearbits(dev, McuTypePla, 0xd38a, 1 << 0))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypePla, 0xd38c, 1 << 0))
		return 1;

	return 0;
}

static int rtl_runtime_suspend_disable(usbdev_t *dev)
{
	if (ocp_write_byte(dev, McuTypePla, PlaCrwecr, CrwecrConfig))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaConfig34, LinkOffWakeEn))
		return 1;

	if (ocp_write_byte(dev, McuTypePla, PlaCrwecr, CrwecrNormal))
		return 1;

	return 0;
}

static int r8153b_eee_disable(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	if (r8153_eee_disable(r8152_dev))
		return 1;

	if (ocp_dword_clearbits(dev, McuTypeUsb, UsbUpsFlags, UpsFlagsEnEee))
		return 1;

	return 0;
}

static int r8153b_hw_phy_cfg(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	if (r8153b_eee_disable(r8152_dev))
		return 1;

	if (ocp_reg_write(r8152_dev, OcpEeeAdv, 0))
		return 1;

	if (ocp_reg_setbits(r8152_dev, OcpNctlCfg, PgaReturnEn))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaPhyPwr, PfmPwmSwitch))
		return 1;

	return 0;
}

static int r8153b_init_priv(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	if (r8153_wait_autoload_done(dev))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, 0))
		return 1;

	if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &data))
		return 1;
	data &= ~BmcrPowerDown;
	if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, data))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, PhyStatLanOn))
		return 1;

	if (ocp_write_word(dev, McuTypeUsb, UsbMscTimer, 0x0fff))
		return 1;

	if (r8153b_power_cut_disable(dev))
		return 1;

	if (r8153b_ups_disable(dev))
		return 1;

	if (r8153b_queue_wake_disable(dev))
		return 1;

	if (rtl_runtime_suspend_disable(dev))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaMisc1, RxdyGatedEn))
		return 1;

	if (ocp_dword_clearbits(dev, McuTypePla, PlaRcr,
				RcrAb | RcrApm | RcrAm))
		return 1;

	if (rtl8152_nic_reset(dev))
		return 1;

	if (rtl_reset_bmu(dev))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypePla, PlaOobCtl, NowIsOob))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaSffSts7, McuBornEn))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbUsbCtrl,
			       RxAggDisable | RxZeroEn))
		return 1;

	if (rtl_tally_reset(dev))
		return 1;

	if (ocp_write_word(dev, McuTypePla, PlaRms, RX_PKT_SIZE))
		return 1;

	if (r8153_set_rx_early_timeout(r8152_dev))
		return 1;

	if (r8153_set_rx_early_size(r8152_dev))
		return 1;

	if (ocp_reg_clearbits(r8152_dev, OcpBaseMii + MiiAnar * 2,
			      AdvertisePauseCap | AdvertisePauseAsym))
		return 1;

	if (r8153b_hw_phy_cfg(r8152_dev))
		return 1;

	if (rtl_enable(r8152_dev))
		return 1;

	return 0;
}

/*
 * RTL8156B (RtlVersion13) support
 */

static int r8153_disable_aldps(R8152Dev *r8152_dev)
{
	uint16_t data;

	if (ocp_reg_read(r8152_dev, OcpPowerCfg, &data))
		return 1;
	data &= ~EnAldps;
	if (ocp_reg_write(r8152_dev, OcpPowerCfg, data))
		return 1;
	mdelay(20);

	return 0;
}

static int r8156b_flash_used(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	if (ocp_read_word(dev, McuTypePla, PlaGphyCtrl, &data))
		return 0;
	if (!(data & GphyFlash))
		return 0;

	if (ocp_read_word(dev, McuTypeUsb, UsbGphyCtrl, &data))
		return 0;
	if (!(data & BypassFlash))
		return 1;

	return 0;
}

static int r8156b_wait_loading_flash(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	int i;
	uint16_t data;

	if (!r8156b_flash_used(r8152_dev))
		return 0;

	for (i = 0; i < 100; i++) {
		if (ocp_read_word(dev, McuTypeUsb, UsbGphyCtrl, &data))
			return 1;
		if (data & GphyPatchDone)
			return 0;
		mdelay(2);
	}

	return 1;
}

#define MiiGbcr 0x9
#define Advertise1000Full 0x1 << 9
#define Advertise2p5gFull 0x1 << 7

static int r8156b_set_speed(R8152Dev *r8152_dev)
{
	uint16_t anar, gbcr, gbcr2,bmcr;

	if (r8152_mdio_read_priv(r8152_dev, MiiAnar, &anar))
		return 1;

	//10M 100M + FC
	anar |= AdvertiseAll | AdvertisePauseCap | AdvertisePauseAsym;
	if (r8152_mdio_write_priv(r8152_dev, MiiAnar, anar))
			return 1;
	//1G
	if (r8152_mdio_read_priv(r8152_dev, MiiGbcr, &gbcr))
		return 1;
	gbcr |= Advertise1000Full;
	if (r8152_mdio_write_priv(r8152_dev, MiiGbcr, gbcr))
			return 1;
	//2.5G
	if (ocp_reg_read(r8152_dev, Ocp10Gbtctl, &gbcr2))
		return 1;
	gbcr2 |= Advertise2p5gFull;
	if (ocp_reg_write(r8152_dev, Ocp10Gbtctl, gbcr2))
			return 1;

	//restart nway
	bmcr = BmcrAutoNegEnable | BmcrReset | BmcrRestartAutoNeg;
	if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, bmcr))
		return 1;

	return 0;
}


static int r8156b_hw_phy_cfg(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	if (r8153b_eee_disable(r8152_dev))
		return 1;

	if (ocp_reg_write(r8152_dev, OcpEeeAdv, 0))
		return 1;

	r8156b_wait_loading_flash(r8152_dev);

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbMisc0, PcutStatus))
		return 1;

	if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &data))
		return 1;
	if (data & BmcrPowerDown) {
		data &= ~BmcrPowerDown;
		if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, data))
			return 1;
	}

	if (r8153_disable_aldps(r8152_dev))
		return 1;

	/* RTL8156B uses PFM mode (not PWM) */
	if (ocp_word_clearbits(dev, McuTypePla, PlaPhyPwr, PfmPwmSwitch))
		return 1;

	/* RTL_VER_13 specific: 2.5G INRX */
	if (ocp_reg_clrsetbits(r8152_dev, 0xac46, 0x00f0, 0x0090))
		return 1;
	if (ocp_reg_clrsetbits(r8152_dev, 0xad30, 0x0003, 0x0001))
		return 1;

	/* EEE parameter */
	if (ocp_reg_write(r8152_dev, 0xb87c, 0x80f5))
		return 1;
	if (ocp_reg_write(r8152_dev, 0xb87e, 0x760e))
		return 1;
	if (ocp_reg_write(r8152_dev, 0xb87c, 0x8107))
		return 1;
	if (ocp_reg_write(r8152_dev, 0xb87e, 0x360e))
		return 1;
	if (ocp_reg_write(r8152_dev, 0xb87c, 0x8551))
		return 1;
	if (ocp_reg_clrsetbits(r8152_dev, 0xb87e, 0xff00, 0x0800))
		return 1;

	/* ADC_PGA parameter */
	if (ocp_reg_clrsetbits(r8152_dev, 0xbf00, 0xe000, 0xa000))
		return 1;
	if (ocp_reg_clrsetbits(r8152_dev, 0xbf46, 0x0f00, 0x0300))
		return 1;

	/* Green Table-PGA, 1G full viterbi */
	if (sram_write(r8152_dev, 0x8044, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x804a, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x8050, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x8056, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x805c, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x8062, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x8068, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x806e, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x8074, 0x2417))
		return 1;
	if (sram_write(r8152_dev, 0x807a, 0x2417))
		return 1;

	/* Nway DACONB parameter */
	if (ocp_reg_clrsetbits(r8152_dev, 0xa4ca, 0x6000, 0x0040))
		return 1;

	/* XG PLL */
	if (ocp_reg_clrsetbits(r8152_dev, 0xbf84, 0xe000, 0xa000))
		return 1;

	/* Enable speed change interrupt */
	if (ocp_reg_setbits(r8152_dev, OcpIntrEn, IntrSpeedForce))
		return 1;

	if (ocp_reg_clearbits(r8152_dev, 0xa428, BIT(9)))
		return 1;
	if (ocp_reg_clearbits(r8152_dev, 0xa5ea, BIT(0)))
		return 1;

	return 0;
}

static int r8156b_init_priv(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	/* ECM options */
	if (ocp_byte_clearbits(dev, McuTypeUsb, UsbEcmOp, EnAllSpeed))
		return 1;
	if (ocp_write_word(dev, McuTypeUsb, UsbSpeedOption, 0))
		return 1;
	if (ocp_word_setbits(dev, McuTypeUsb, UsbEcmOption, BypassMacReset))
		return 1;
	if (ocp_word_setbits(dev, McuTypeUsb, UsbU2p3Ctrl, RxDetect8))
		return 1;

	/* Disable ALDPS */
	if (r8153_disable_aldps(r8152_dev))
		return 1;

	/* Disable U1/U2 */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbLpmConfig, LpmU1u2En))
		return 1;

	/* Wait for flash firmware loading */
	if (r8156b_wait_loading_flash(r8152_dev))
		return 1;

	if (r8153_wait_autoload_done(dev))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, 0))
		return 1;

	/* Handle EXT_INIT state */
	if (ocp_reg_read(r8152_dev, OcpPhyStatus, &data))
		return 1;
	if ((data & 0x07) == PhyStatExtInit) {
		if (ocp_reg_clearbits(r8152_dev, 0xa468, BIT(3) | BIT(1)))
			return 1;
		if (ocp_reg_clearbits(r8152_dev, 0xa466, BIT(0)))
			return 1;
	}

	/* Wake PHY */
	if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &data))
		return 1;
	data &= ~BmcrPowerDown;
	if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, data))
		return 1;

	if (r8153_wait_for_phy_status(r8152_dev, PhyStatLanOn))
		return 1;

	/* Disable U2P3 */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbU2p3Ctrl, U2p3En))
		return 1;

	/* MSC timer: 0xfff * 8ms = 32760ms */
	if (ocp_write_word(dev, McuTypeUsb, UsbMscTimer, 0x0fff))
		return 1;

	/* Power cut disable */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbPowerCut, PwrEn))
		return 1;
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbMisc0, PcutStatus))
		return 1;

	/* Clear SLOT_EN */
	if (ocp_word_clearbits(dev, McuTypePla, PlaRcr, SlotEn))
		return 1;

	/* Enable flow control */
	if (ocp_word_setbits(dev, McuTypePla, PlaCpcr, FlowCtrlEn))
		return 1;

	/* FC timer: 600ms */
	if (ocp_write_word(dev, McuTypeUsb, UsbFcTimer, CtrlTimerEn | (600 / 8)))
		return 1;

	/* DACK_DET_EN check for AUTO_SPEEDUP */
	if (ocp_read_word(dev, McuTypePla, PlaPolarGpioCtrl, &data))
		return 1;
	if (!(data & DackDetEn)) {
		if (ocp_word_clearbits(dev, McuTypeUsb, UsbFwCtrl, AutoSpeedup))
			return 1;
		if (ocp_word_setbits(dev, McuTypeUsb, UsbFwCtrl, FlowCtrlPatch2))
			return 1;
	} else {
		if (ocp_word_clearbits(dev, McuTypeUsb, UsbFwCtrl, AutoSpeedup))
			return 1;
	}

	if (ocp_word_setbits(dev, McuTypeUsb, UsbFwTask, FcPatchTask))
		return 1;

	/* Disable MAC clock speed down */
	if (ocp_word_clearbits(dev, McuTypePla, PlaMacPwrCtrl2, 0x0001))
		return 1;

	/* Disable MCU spdown */
	if (ocp_word_clearbits(dev, McuTypePla, PlaMacPwrCtrl3, 0x0080))
		return 1;

	/* MDIO force mode */
	if (ocp_reg_clearbits(r8152_dev, 0xa5b4, BIT(15)))
		return 1;

	if (rtl_tally_reset(dev))
		return 1;

	/* OOB exit: rxdy gated enable */
	if (ocp_word_setbits(dev, McuTypePla, PlaMisc1, RxdyGatedEn))
		return 1;

	/* Teredo off */
	if (ocp_write_byte(dev, McuTypePla, 0xbe40, 0xff))
		return 1;

	/* Clear RCR */
	if (ocp_dword_clearbits(dev, McuTypePla, PlaRcr, RcrAb | RcrApm | RcrAm))
		return 1;

	if (r8156b_hw_phy_cfg(r8152_dev))
		return 1;

	if (r8156b_set_speed(r8152_dev))
		return 1;

	if (rtl8152_nic_reset(dev))
		return 1;

	if (rtl_reset_bmu(dev))
		return 1;

	/* Clear NOW_IS_OOB */
	if (ocp_byte_clearbits(dev, McuTypePla, PlaOobCtl, 0x80))
		return 1;

	/* Clear MCU_BORW_EN */
	if (ocp_word_clearbits(dev, McuTypePla, PlaSffSts7, 0x4000))
		return 1;

	/* Share FIFO settings */
	if (ocp_write_word(dev, McuTypePla, 0xc0a2, 0x08))
		return 1;
	if (ocp_write_word(dev, McuTypePla, 0xe618, 512 / 64))
		return 1;
	if (ocp_write_word(dev, McuTypePla, 0xe61a, 2048 / 8))
		return 1;

	/* Disable MCU spdown (again) */
	if (ocp_word_clearbits(dev, McuTypePla, PlaMacPwrCtrl3, 0x0080))
		return 1;

	/* Clear speed option power down */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbSpeedOption, RgPwrdnEn | AllSpeedOff))
		return 1;

	/* RX buf threshold */
	if (ocp_write_dword(dev, McuTypeUsb, 0xd40c, 0x00600400))
		return 1;

	/* RX aggregation */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbUsbCtrl, RxAggDisable | RxZeroEn))
		return 1;

	/* FC parameter */
	if (ocp_write_word(dev, McuTypePla, 0xc0a6, (2048 + 6 * 1024) / 16))
		return 1;
	if (ocp_write_word(dev, McuTypePla, 0xc0aa, (2048 + 14 * 1024) / 16))
		return 1;

	/* Clear IDLE_SPDWN_EN */
	if (ocp_word_clearbits(dev, McuTypePla, PlaMacPwrCtrl4, 0x0002))
		return 1;

	/* FC_PATCH_TASK toggle */
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbFwTask, FcPatchTask))
		return 1;
	mdelay(2);
	if (ocp_word_setbits(dev, McuTypeUsb, UsbFwTask, FcPatchTask))
		return 1;

	if (r8153_set_rx_early_timeout(r8152_dev))
		return 1;

	if (r8153_set_rx_early_size(r8152_dev))
		return 1;

	if (rtl_enable(r8152_dev))
		return 1;

	return 0;
}

/*
 * RTL8152B (RtlVersion01, RtlVersion02, RtlVersion07) support
 */

static int r8152b_disable_aldps(R8152Dev *r8152_dev)
{
	if (ocp_reg_write(r8152_dev, OcpAldpsConfig,
			  Enpdnps | Linkena | DisSdsave))
		return 1;
	mdelay(20);

	return 0;
}

static int r8152_power_cut_disable(usbdev_t *dev)
{
	if (ocp_word_clearbits(dev, McuTypeUsb, UsbUpsCtrl, PowerCut))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbPmCtrlStatus,
			       ResumeIndicate))
		return 1;

	return 0;
}

static int r8152_mmd_write(R8152Dev *r8152_dev, uint16_t dev_addr,
			   uint16_t reg, uint16_t val)
{
	if (ocp_reg_write(r8152_dev, OcpEeeAr, FunAddr | dev_addr))
		return 1;
	if (ocp_reg_write(r8152_dev, OcpEeeData, reg))
		return 1;
	if (ocp_reg_write(r8152_dev, OcpEeeAr, FunData | dev_addr))
		return 1;
	if (ocp_reg_write(r8152_dev, OcpEeeData, val))
		return 1;
	if (ocp_reg_write(r8152_dev, OcpEeeAr, 0x0000))
		return 1;

	return 0;
}

static int r8152_eee_disable(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;

	if (ocp_word_clearbits(dev, McuTypePla, PlaEeeCr, EeeRxEn | EeeTxEn))
		return 1;

	if (ocp_reg_clrsetbits(r8152_dev, OcpEeeConfig1,
			       SdRiseTimeMask | Eee10Cap | EeeNwayEn |
			       TxQuietEn | RxQuietEn,
			       SdRiseTime7))
		return 1;

	if (ocp_reg_clearbits(r8152_dev, OcpEeeConfig2,
			      RgDacquietEn | RgLdvquietEn))
		return 1;

	if (ocp_reg_clrsetbits(r8152_dev, OcpEeeConfig3, FastSnrMask,
			       FastSnr511))
		return 1;

	if (r8152_mmd_write(r8152_dev, MdioMmdAn, MdioAnEeeAdv, 0))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaEeepCr, EeepCrEeepTx))
		return 1;

	return 0;
}

static int r8152b_set_speed(R8152Dev *r8152_dev)
{
	uint16_t anar, bmcr;
	int i;

	if (r8152_mdio_read_priv(r8152_dev, MiiAnar, &anar))
		return 1;

	anar |= AdvertiseAll | AdvertisePauseCap | AdvertisePauseAsym;
	if (r8152_mdio_write_priv(r8152_dev, MiiAnar, anar))
		return 1;

	bmcr = BmcrAutoNegEnable | BmcrRestartAutoNeg | BmcrReset;
	if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, bmcr))
		return 1;

	for (i = 0; i < 50; i++) {
		mdelay(20);
		if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &bmcr))
			return 1;
		if (!(bmcr & BmcrReset))
			return 0;
	}

	return 1;
}

static int r8152b_teredo_off(usbdev_t *dev)
{
	if (ocp_word_clearbits(dev, McuTypePla, PlaTeredoCfg,
			       TeredoSel | TeredoRsEventMask | OobTeredoEn))
		return 1;
	if (ocp_write_word(dev, McuTypePla, PlaWdt6Ctrl, Wdt6SetMode))
		return 1;
	if (ocp_write_word(dev, McuTypePla, PlaRealwowTimer, 0))
		return 1;
	if (ocp_write_dword(dev, McuTypePla, PlaTeredoTimer, 0))
		return 1;

	return 0;
}

static int rtl8152_wait_link_list_ready(usbdev_t *dev)
{
	uint8_t data;
	int i;

	for (i = 0; i < 500; i++) {
		if (ocp_read_byte(dev, McuTypePla, PlaOobCtl, &data))
			return 1;
		if (data & LinkListReady)
			return 0;
		mdelay(2);
	}

	return 1;
}

static int rtl8152_reinit_ll(usbdev_t *dev)
{
	if (rtl8152_wait_link_list_ready(dev))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaSffSts7, ReInitLl))
		return 1;

	if (rtl8152_wait_link_list_ready(dev))
		return 1;

	return 0;
}

static int r8152b_exit_oob(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;

	if (ocp_dword_clearbits(dev, McuTypePla, PlaRcr, RcrAcptAll))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaMisc1, RxdyGatedEn))
		return 1;

	if (r8152b_teredo_off(dev))
		return 1;

	if (ocp_write_byte(dev, McuTypePla, PlaCrwecr, CrwecrNormal))
		return 1;
	if (ocp_write_byte(dev, McuTypePla, PlaCr, 0x00))
		return 1;

	if (ocp_byte_clearbits(dev, McuTypePla, PlaOobCtl, NowIsOob))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaSffSts7, McuBornEn))
		return 1;

	if (rtl8152_reinit_ll(dev))
		return 1;

	if (rtl8152_nic_reset(dev))
		return 1;

	/* RX share FIFO credit full / near-full thresholds */
	if (ocp_write_dword(dev, McuTypePla, PlaRxfifoCtrl0, RxfifoThr1Normal))
		return 1;

	if (dev->speed == FULL_SPEED || dev->speed == LOW_SPEED) {
		if (ocp_write_dword(dev, McuTypePla, PlaRxfifoCtrl1,
				    RxfifoThr2Full))
			return 1;
		if (ocp_write_dword(dev, McuTypePla, PlaRxfifoCtrl2,
				    RxfifoThr3Full))
			return 1;
	} else {
		if (ocp_write_dword(dev, McuTypePla, PlaRxfifoCtrl1,
				    RxfifoThr2High))
			return 1;
		if (ocp_write_dword(dev, McuTypePla, PlaRxfifoCtrl2,
				    RxfifoThr3High))
			return 1;
	}

	/* TX share FIFO free credit full threshold */
	if (ocp_write_dword(dev, McuTypePla, PlaTxfifoCtrl, TxfifoThrNormal2))
		return 1;

	if (ocp_write_byte(dev, McuTypeUsb, UsbTxAgg, TxAggMaxThreshold))
		return 1;
	if (ocp_write_dword(dev, McuTypeUsb, UsbRxBufTh, RxThrHigh))
		return 1;
	if (ocp_write_dword(dev, McuTypeUsb, UsbTxDma,
			    TestModeDisable | TxSizeAdjust1))
		return 1;

	if (ocp_word_clearbits(dev, McuTypePla, PlaCpcr, CpcrRxVlan))
		return 1;

	if (ocp_write_word(dev, McuTypePla, PlaRms, RX_PKT_SIZE))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaTcr0, Tcr0AutoFifo))
		return 1;

	return 0;
}

static int r8152b_init_priv(R8152Dev *r8152_dev)
{
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)r8152_dev->net_dev.dev_data;
	usbdev_t *dev = gen_dev->dev;
	uint16_t data;

	if (r8152_mdio_read_priv(r8152_dev, MiiBmcr, &data))
		return 1;
	if (data & BmcrPowerDown) {
		data &= ~BmcrPowerDown;
		if (r8152_mdio_write_priv(r8152_dev, MiiBmcr, data))
			return 1;
	}

	if (r8152b_disable_aldps(r8152_dev))
		return 1;

	if (r8152_dev->version == RtlVersion01) {
		if (ocp_word_clearbits(dev, McuTypePla, PlaLedFeature,
				       LedModeMask))
			return 1;
	}

	if (r8152_power_cut_disable(dev))
		return 1;

	if (rtl_runtime_suspend_disable(dev))
		return 1;

	if (ocp_word_setbits(dev, McuTypePla, PlaPhyPwr,
			     Tx10mIdleEn | PfmPwmSwitch))
		return 1;

	if (ocp_dword_clrsetbits(dev, McuTypePla, PlaMacPwrCtrl,
				 McuClkRatioMask, McuClkRatio | D3ClkGatedEn))
		return 1;

	if (ocp_write_word(dev, McuTypePla, PlaGphyIntrImr,
			   GphyStsMsk | SpeedDownMsk |
			   SpdwnRxdvMsk | SpdwnLinkchgMsk))
		return 1;

	if (rtl_tally_reset(dev))
		return 1;

	if (ocp_word_clearbits(dev, McuTypeUsb, UsbUsbCtrl,
			       RxAggDisable | RxZeroEn))
		return 1;

	if (r8152b_exit_oob(r8152_dev))
		return 1;

	if (r8152_eee_disable(r8152_dev))
		return 1;

	if (r8152b_set_speed(r8152_dev))
		return 1;

	if (rtl_enable(r8152_dev))
		return 1;

	return 0;
}

/*
 * The higher-level commands
 */

static int rtl8152_init(NetDevice *net_dev)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)net_dev->dev_data;
	usbdev_t *usb_dev = gen_dev->dev;

	printf("R8152: Initializing\n");

	if (usb_eth_init_endpoints(usb_dev, &r8152_dev->bulk_in, 1,
				   &r8152_dev->bulk_out, 2)) {
		printf("R8152: Problem with the endpoints.\n");
		return 1;
	}

	if (get_version(usb_dev, &r8152_dev->version)) {
		printf("R8152: Problem when getting version.\n");
		return 1;
	}

	switch (r8152_dev->version) {
	case RtlVersion01:
	case RtlVersion02:
	case RtlVersion07:
		if (r8152b_init_priv(r8152_dev))
			return 1;
		break;
	case RtlVersion03:
	case RtlVersion04:
	case RtlVersion05:
	case RtlVersion06:
		if (r8153_init_priv(r8152_dev))
			return 1;
		break;
	case RtlVersion08:
	case RtlVersion09:
	case RtlVersion14:
		if (r8153b_init_priv(r8152_dev))
			return 1;
		break;
	case RtlVersion13:
		if (r8156b_init_priv(r8152_dev))
			return 1;
		break;
	}

	printf("R8152: Done initializing\n");
	return 0;
}

static int rtl8152_mdio_read(NetDevice *net_dev, uint8_t loc, uint16_t *val)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);

	return r8152_mdio_read_priv(r8152_dev, loc, val);
}

static int rtl8152_mdio_write(NetDevice *net_dev, uint8_t loc, uint16_t val)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);

	return r8152_mdio_write_priv(r8152_dev, loc, val);
}

enum { TxFs = 1u << 31, TxLs = 1u << 30 };

static int rtl8152_send(NetDevice *net_dev, void *buf, uint16_t len)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)net_dev->dev_data;
	usbdev_t *usb_dev = gen_dev->dev;
	uint32_t tx_desc[2];

	static uint8_t msg[CONFIG_UIP_BUFSIZE + sizeof(tx_desc)];

	if (len > sizeof(msg) - sizeof(tx_desc)) {
		printf("R8152: Packet size %u is too large.\n", len);
		return 1;
	}
	tx_desc[0] = htole32(len | TxFs | TxLs);
	tx_desc[1] = htole32(0);
	memcpy(msg, tx_desc, sizeof(tx_desc));
	memcpy(msg + sizeof(tx_desc), buf, len);

	return (usb_dev->controller->bulk_timeout(r8152_dev->bulk_out,
						  len + sizeof(tx_desc), msg,
						  USB_ETH_BULK_POLL_TIMEOUT_US)
		< 0);
}

static int rtl8152_recv(NetDevice *net_dev, void *buf, uint16_t *len,
			int maxlen)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)net_dev->dev_data;
	usbdev_t *usb_dev = gen_dev->dev;

	uint32_t rx_desc[6];
	int32_t packet_len;
	static int32_t buf_size = 0;
	static uint8_t msg[R8152_RX_BUF_SIZE >
			   ETHERNET_MAX_FRAME_SIZE + sizeof(rx_desc) ?
			   R8152_RX_BUF_SIZE :
			   ETHERNET_MAX_FRAME_SIZE + sizeof(rx_desc)];
	static int32_t offset, partial;
	static uint64_t last_poll = 0;

	/* Wait at least 20 us between polling for receive. */
	while (timer_us(last_poll) < 20);
	last_poll = timer_us(0);

	if (partial || offset >= buf_size) {
		offset = 0;
		buf_size = usb_dev->controller->bulk_timeout(r8152_dev->bulk_in,
				sizeof(msg) - partial, msg + partial,
				USB_ETH_BULK_POLL_TIMEOUT_US);
		if (buf_size == USB_TIMEOUT) {
			*len = 0;
			return 0;
		} else if (buf_size < 0) {
			printf("R8152: Bulk read error %#x\n", buf_size);
			return 1;
		}
		buf_size += partial;
		partial = 0;
	}

	*len = 0;
	if (buf_size < offset + sizeof(rx_desc))
		return 0;

	memcpy(&rx_desc, msg + offset, sizeof(rx_desc));
	packet_len = le32toh(rx_desc[0]) & 0x7fff;
	packet_len -= 4;

	if (packet_len > maxlen ||
	    offset + sizeof(rx_desc) + packet_len > sizeof(msg)) {
		buf_size = 0;
		offset = 0;
		printf("R8152: Packet is too large.\n");
		return 1;
	}

	if  (offset == 0 && packet_len > buf_size) {
		partial = buf_size;
		return 0;
	}

	*len = packet_len;
	memcpy(buf, msg + offset + sizeof(rx_desc), packet_len);
	offset += sizeof(rx_desc) + packet_len + 4;
	offset = ALIGN_UP(offset, 8);

	return 0;
}

static const uip_eth_addr *rtl8152_get_mac(NetDevice *net_dev)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)net_dev->dev_data;
	usbdev_t *usb_dev = gen_dev->dev;

	uint8_t data[8];

	if (ocp_read(usb_dev, PlaIdr, sizeof(data), data, McuTypePla))
		return NULL;

	memcpy(&r8152_dev->mac_addr, data, sizeof(uip_eth_addr));
	return &r8152_dev->mac_addr;
}


/*
 * Code to plug the driver into the USB and network stacks.
 */

/* Supported usb ethernet dongles. */
static const UsbEthId r8152_supported_ids[] = {
	/* Realtek */
	{ 0x0bda, 0x8050 },
	{ 0x0bda, 0x8152 },
	{ 0x0bda, 0x8153 },
	{ 0x0bda, 0x8156 },
	/* Microsoft */
	{ 0x045e, 0x07ab },
	{ 0x045e, 0x07c6 },
	/* Samsung */
	{ 0x04e8, 0xa101 },
	/* Lenovo */
	{ 0x17ef, 0x304f },
	{ 0x17ef, 0x3052 },
	{ 0x17ef, 0x3054 },
	{ 0x17ef, 0x3057 },
	{ 0x17ef, 0x3062 },
	{ 0x17ef, 0x3069 },
	{ 0x17ef, 0x7205 },
	{ 0x17ef, 0x720a },
	{ 0x17ef, 0x720b },
	{ 0x17ef, 0x720c },
	{ 0x17ef, 0x7214 },
	/* Linksys */
	{ 0x13b1, 0x0041 },
	/* Nvidia */
	{ 0x0955, 0x09ff },
	/* TP-Link */
	{ 0x2357, 0x0601 },
};

static NetDevice *r8152_alloc(struct GenericUsbDevice *usb_dev)
{
	R8152Dev *r8152_dev = xmalloc(sizeof(R8152Dev));
	if (!r8152_dev)
		return NULL;

	memset(r8152_dev, 0, sizeof(R8152Dev));
	r8152_dev->net_dev.dev_data = usb_dev;
	r8152_dev->net_dev.recv_window = R8152_RECV_WINDOW;
	return &r8152_dev->net_dev;
}

static void r8152_free(NetDevice *net_dev)
{
	R8152Dev *r8152_dev = container_of(net_dev, R8152Dev, net_dev);
	free(r8152_dev);
}

static UsbEthDriver r8152_usb_driver = {
	.supported_ids = r8152_supported_ids,
	.num_supported_ids = ARRAY_SIZE(r8152_supported_ids),
	.alloc = &r8152_alloc,
	.free = &r8152_free,
	.ops = {
		.init = &rtl8152_init,
		.ready = &mii_ready,
		.recv = &rtl8152_recv,
		.send = &rtl8152_send,
		.get_mac = &rtl8152_get_mac,
		.mdio_read = &rtl8152_mdio_read,
		.mdio_write = &rtl8152_mdio_write,
	},
};

static int r8152_driver_register(void)
{
	list_insert_after(&r8152_usb_driver.list_node, &usb_eth_drivers);
	return 0;
}

INIT_FUNC(r8152_driver_register);
