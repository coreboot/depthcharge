// SPDX-License-Identifier: GPL-2.0
/* Copyright 2024 Google LLC. */

#include <assert.h>
#include <endian.h>
#include <libpayload.h>
#include <stdint.h>
#include <usb/usb.h>

#include "base/init_funcs.h"
#include "drivers/bus/usb/usb.h"
#include "fastboot/fastboot.h"
#include "fastboot/log.h"
#include "fastboot/usb.h"

/* USB device ID that can be used as fastboot transport */
#define PL27A1_VID 0x067b
#define PL27A1_PID 0x27a7
/* Google VID is used for all ALinks */
#define GOOGLE_VID 0x18d1
#define ALINK_CABLE_PID 0x506d
#define ALINK_DONGLE_PID 0x506e
#define ALINKQ_DONGLE_PID 0x506f
#define MAUI_PID 0x5084

/* Indexes of endpoints used for fastboot transport */
#define FB_EP_IN 0x89
#define FB_EP_OUT 0x08

/* Wait 100ms for transaction. If it timeouts, probably other side doesn't send anything. */
#define BULK_POLL_TIMEOUT_US 100000

/* Language ID of English (United States) for USB string descriptors */
#define USB_LANGID_EN_US 0x0409
/* Maximum length of a USB string descriptor (bLength is a single byte) */
#define USB_STRING_DESC_MAX_LEN 255

/* Prolific PL27A1 host-to-host vendor reset control request */
#define PL27A1_RST_REQ 0xf8
#define PL27A1_BCD_V2 0x0200
#define PL27A1_BCD_V3 0x0300
#define PL27A1_RST_VAL_V2 0x27a7
#define PL27A1_RST_IDX_V2 0x05a7
#define PL27A1_RST_VAL_V3 0x27a1
#define PL27A1_RST_IDX_V3 0x64f5
/*
 * controller->bulk() only pushes the final OKAY into PL27A1's Port B FIFO;
 * 20 ms (~160 HS/SS microframes) gives the host PC's bulk IN URB on Port A
 * margin to drain it before RST_REQ clears the bridge FIFOs.
 */
#define PL27A1_RST_FLUSH_MS 20

typedef struct UsbFastbootDevice {
	struct list_node list_node;
	struct FastbootOps fb_session;
	endpoint_t *bulk_in;
	endpoint_t *bulk_out;
	usbdev_t *usb_dev;
	enum fastboot_transport_state state;
	/* Sending timed out, so drop the rest of the response */
	bool timed_out;
	/* Serial number string, or NULL if not read yet */
	char *serial;
} UsbFastbootDevice;

static bool is_usb_fastboot_in_use(UsbFastbootDevice *usb_fb_dev)
{
	return usb_fb_dev->bulk_in != NULL && usb_fb_dev->bulk_out != NULL;
}

static int usb_fastboot_send(struct FastbootOps *fb, void *buf, size_t len)
{
	UsbFastbootDevice *usb_fb_dev = container_of(fb, UsbFastbootDevice, fb_session);
	int ret;

	/*
	 * If a packet timed out, the host stopped reading the response (e.g. host fastboot
	 * was killed). Each further packet would also block for the whole bulk transfer
	 * timeout, which freezes the UI for minutes on long responses such as "getvar all".
	 * Drop the rest of the response until the host sends something again.
	 */
	if (usb_fb_dev->timed_out)
		return 1;

	ret = usb_fb_dev->usb_dev->controller->bulk(usb_fb_dev->bulk_out, len, buf, 0);
	if (ret == USB_TIMEOUT) {
		printf("USBFB: Bulk write timed out, dropping the rest of the response\n");
		usb_fb_dev->timed_out = true;
	}

	return ret < 0;
}

static int usb_fastboot_recv(UsbFastbootDevice *usb_fb_dev, void *buf, size_t *len,
			     int maxlen)
{
	int32_t buf_size;

	buf_size = usb_fb_dev->usb_dev->controller->bulk_timeout(
			usb_fb_dev->bulk_in, maxlen, buf, BULK_POLL_TIMEOUT_US);
	if (buf_size == USB_TIMEOUT) {
		return buf_size;
	} else if (buf_size < 0) {
		printf("USBFB: Bulk read error %#x\n", buf_size);
		return 1;
	}
	*len = buf_size;

	return 0;
}

static void usb_fastboot_reset_bridge(UsbFastbootDevice *usb_fb_dev)
{
	usbdev_t *dev = usb_fb_dev->usb_dev;
	device_descriptor_t *dd = (device_descriptor_t *)dev->descriptor;
	dev_req_t dr = {
		.data_dir = host_to_device,
		.req_type = vendor_type,
		.req_recp = dev_recp,
		.bRequest = PL27A1_RST_REQ,
		.wValue = dd->bcdDevice >= PL27A1_BCD_V3 ?
			  PL27A1_RST_VAL_V3 : PL27A1_RST_VAL_V2,
		.wIndex = dd->bcdDevice >= PL27A1_BCD_V3 ?
			  PL27A1_RST_IDX_V3 : PL27A1_RST_IDX_V2,
		.wLength = 0,
	};

	if (dd->bcdDevice < PL27A1_BCD_V2)
		return;

	if (!usb_fb_dev->timed_out)
		mdelay(PL27A1_RST_FLUSH_MS);

	/* PL27A1 disconnects immediately upon receiving RST_REQ */
	dev->controller->control(dev, OUT, sizeof(dr), &dr, 0, NULL);
}

static void usb_fastboot_release(struct FastbootOps *fb)
{
	UsbFastbootDevice *usb_fb_dev = container_of(fb, UsbFastbootDevice, fb_session);

	if (usb_fb_dev->usb_dev == NULL) {
		/* Device is no longer present, free the whole structure */
		free(usb_fb_dev->serial);
		free(usb_fb_dev);
	} else {
		/* Mark the device as not in use and reset the H2H bridge */
		usb_fb_dev->bulk_in = NULL;
		usb_fb_dev->bulk_out = NULL;
		usb_fastboot_reset_bridge(usb_fb_dev);
	}
}

static enum fastboot_transport_state usb_fastboot_poll(struct FastbootOps *fb)
{
	UsbFastbootDevice *usb_fb_dev = container_of(fb, UsbFastbootDevice, fb_session);

	usb_poll();

	return usb_fb_dev->state;
}

static void usb_fastboot_dev_poll(usbdev_t *dev)
{
	char packet_buffer[FASTBOOT_COMMAND_MAX];
	size_t len;
	GenericUsbDevice *gen_dev = (GenericUsbDevice *)dev->data;
	UsbFastbootDevice *usb_fb_dev = (UsbFastbootDevice *)gen_dev->dev_data;

	usb_fb_dev->state = FASTBOOT_TRANSPORT_IDLE;

	/* Process only Alink in use */
	if (!is_usb_fastboot_in_use(usb_fb_dev))
		return;

	fastboot_log_set_active(usb_fb_dev->fb_session.log);

	if (usb_fastboot_recv(usb_fb_dev, packet_buffer, &len, sizeof(packet_buffer)))
		goto exit;

	/* Fastboot protocol documentation says that zero-length packets should be ignored */
	if (len == 0)
		goto exit;

	/* The host sent something, so it is reading responses again */
	usb_fb_dev->timed_out = false;
	fastboot_handle_packet(&usb_fb_dev->fb_session, packet_buffer, len);
	/* We received something, assume that it is a good idea to check for more data */
	usb_fb_dev->state = FASTBOOT_TRANSPORT_RX_IN_PROGRESS;
exit:
	fastboot_log_set_active(NULL);
}

static int usb_fastboot_init_endpoints(usbdev_t *dev, UsbFastbootDevice *usb_fb_dev)
{
	endpoint_t *in = NULL;
	endpoint_t *out = NULL;

	for (int i = 0; i < dev->num_endp; i++) {
		if (!in && dev->endpoints[i].endpoint == FB_EP_IN &&
		    dev->endpoints[i].type == BULK &&
		    dev->endpoints[i].direction == IN)
			in = &dev->endpoints[i];
		else if (!out && dev->endpoints[i].endpoint == FB_EP_OUT &&
			 dev->endpoints[i].type == BULK &&
			 dev->endpoints[i].direction == OUT)
			out = &dev->endpoints[i];

		if (in && out) {
			usb_fb_dev->bulk_in = in;
			usb_fb_dev->bulk_out = out;
			usb_fb_dev->timed_out = false;
			return 0;
		}
	}

	printf("USBFB: Problem with the endpoints.\n");
	return 1;
}

static int usb_fastboot_get_string_desc(usbdev_t *dev, uint8_t index, uint8_t *buf, int len)
{
	dev_req_t dr = {
		.data_dir = device_to_host,
		.req_type = standard_type,
		.req_recp = dev_recp,
		.bRequest = GET_DESCRIPTOR,
		.wValue = DT_STR << 8 | index,
		.wIndex = USB_LANGID_EN_US,
		.wLength = len,
	};

	return dev->controller->control(dev, IN, sizeof(dr), &dr, len, buf);
}

/*
 * Read the serial number string descriptor of the USB device as an ASCII
 * string. For the Alink cable, it's the same serial number seen by the host on
 * the other side (e.g. listed by `adb devices`). Return a newly allocated
 * string, or NULL on failure.
 */
static char *usb_fastboot_read_serial(usbdev_t *dev)
{
	device_descriptor_t *dd = (device_descriptor_t *)dev->descriptor;
	/* uint16_t for the alignment of the UTF-16 characters after the header */
	uint16_t desc[(USB_STRING_DESC_MAX_LEN + 1) / 2];
	uint8_t *buf = (uint8_t *)desc;
	int len;

	if (!dd->iSerialNumber)
		return NULL;

	/* Read the descriptor header first to get the full length */
	len = usb_fastboot_get_string_desc(dev, dd->iSerialNumber, buf, 2);
	if (len != 2 || buf[1] != DT_STR || buf[0] < 4)
		return NULL;

	/* Both reads must have at least one character (2-byte header + 2 bytes) */
	len = usb_fastboot_get_string_desc(dev, dd->iSerialNumber, buf, buf[0]);
	len = MIN(len, buf[0]);
	if (len < 4 || buf[1] != DT_STR)
		return NULL;

	return utf16le_to_ascii(&desc[1], (len - 2) / 2);
}

/* List of all Alink devices probed */
static struct list_node alink_devices;

static struct FastbootOps *usb_fastboot_get_dev(void)
{
	UsbFastbootDevice *list_dev;

	/* Find first unused and valid Alink cable */
	list_for_each(list_dev, alink_devices, list_node) {
		if (is_usb_fastboot_in_use(list_dev))
			continue;

		if (!usb_fastboot_init_endpoints(list_dev->usb_dev, list_dev)){
			/*
			 * This Alink seems to be OK. If the serial can't be read, leave
			 * it empty so that only the connection status is shown, and try
			 * again on the next session.
			 */
			if (!list_dev->serial) {
				list_dev->serial =
					usb_fastboot_read_serial(list_dev->usb_dev);
				if (list_dev->serial)
					list_dev->fb_session.serial = list_dev->serial;
			}
			if (!list_dev->serial)
				printf("USBFB: Failed to read the Alink serial\n");
			else
				printf("USBFB: Using Alink with serial: %s\n",
				       list_dev->serial);
			return &list_dev->fb_session;
		}
	}

	return NULL;
}

static int usb_fastboot_probe(GenericUsbDevice *dev)
{
	UsbFastbootDevice *usb_fb_dev;
	device_descriptor_t *dd = (device_descriptor_t *)dev->dev->descriptor;

	if (!(dd->idVendor == PL27A1_VID && dd->idProduct == PL27A1_PID) &&
	    !(dd->idVendor == GOOGLE_VID && (dd->idProduct == ALINK_CABLE_PID ||
					     dd->idProduct == ALINK_DONGLE_PID ||
					     dd->idProduct == ALINKQ_DONGLE_PID ||
					     dd->idProduct == PL27A1_PID ||
					     dd->idProduct == MAUI_PID)))
		return 0;

	usb_fb_dev = xzalloc(sizeof(UsbFastbootDevice));

	dev->dev_data = usb_fb_dev;
	usb_fb_dev->usb_dev = dev->dev;
	usb_fb_dev->usb_dev->poll = usb_fastboot_dev_poll;
	usb_fb_dev->fb_session.poll = usb_fastboot_poll;
	usb_fb_dev->fb_session.send_packet = usb_fastboot_send;
	usb_fb_dev->fb_session.release = usb_fastboot_release;
	usb_fb_dev->fb_session.type = FASTBOOT_USB_CONN;
	/* Empty until the serial is read when the device is used for fastboot */
	usb_fb_dev->fb_session.serial = "";

	list_insert_after(&usb_fb_dev->list_node, &alink_devices);

	return 1;
}

static void usb_fastboot_remove(GenericUsbDevice *dev)
{
	UsbFastbootDevice *usb_fb_dev = (UsbFastbootDevice *)dev->dev_data;

	list_remove(&usb_fb_dev->list_node);

	if (is_usb_fastboot_in_use(usb_fb_dev)) {
		/* Disconnect fastboot and wait for FastbootOps.release */
		usb_fb_dev->fb_session.state = DISCONNECTED;
		usb_fb_dev->fb_session.serial = NULL;
		usb_fb_dev->bulk_in = NULL;
		usb_fb_dev->bulk_out = NULL;
		usb_fb_dev->usb_dev = NULL;
	} else {
		free(usb_fb_dev->serial);
		free(usb_fb_dev);
	}
}

static GenericUsbDriver usb_fastboot_driver = {
	.probe = &usb_fastboot_probe,
	.remove = &usb_fastboot_remove,
};

static int usb_fastboot_driver_register(void)
{
	list_insert_after(&usb_fastboot_driver.list_node,
			  &generic_usb_drivers);

	return 0;
}
INIT_FUNC(usb_fastboot_driver_register);

struct FastbootOps *fastboot_setup_usb(void)
{
	struct FastbootOps *fb = NULL;
	int try = 0;

	do {
		/* Set up the usb stack */
		usb_poll();

		fb = usb_fastboot_get_dev();
		try++;
	} while (fb == NULL && try <= 3);

	return fb;
}
