// SPDX-License-Identifier: MIT
// Copyright (C) 2015, 2017, 2026 David Lechner <david@lechnology.com>
//
// USB gadget for LEGO MINDSTORMS EV3: a network connection to a computer.
//
// usage: ev3-usb up <udc>      <udc> is the name of the USB device controller,
//        ev3-usb down          such as "musb-hdrc.1.auto"
//
// See Documentation/usb/gadget_configfs.rst in the kernel.

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define GADGET "/sys/kernel/config/usb_gadget/ev3dev"
#define BOARD_INFO "/sys/class/board-info/board0/uevent"

// Paths are relative to GADGET, except for the targets of links.

static void make_dir(const char *path)
{
	if (mkdir(path, 0755) < 0)
		err(EXIT_FAILURE, "%s", path);
}

static void make_link(const char *target, const char *path)
{
	if (symlink(target, path) < 0)
		err(EXIT_FAILURE, "%s", path);
}

static void write_file(const char *path, const char *value)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);

	// The kernel wants all of it in one write. It removes the newline.
	if (fd < 0 || dprintf(fd, "%s\n", value) < 0)
		err(EXIT_FAILURE, "%s", path);

	close(fd);
}

// An interrupted "up" or "down" can leave only some of the files.

static void remove_dir(const char *path)
{
	if (rmdir(path) < 0 && errno != ENOENT)
		err(EXIT_FAILURE, "%s", path);
}

static void remove_link(const char *path)
{
	if (unlink(path) < 0 && errno != ENOENT)
		err(EXIT_FAILURE, "%s", path);
}

// The serial number is the MAC address of the Bluetooth chip without colons,
// as in the LEGO firmware.
static void read_serial(char serial[13])
{
	char line[128];
	FILE *file = fopen(BOARD_INFO, "re");

	while (file && fgets(line, sizeof(line), file)) {
		if (sscanf(line, "BOARD_INFO_SERIAL_NUM=%12[0-9A-F]", serial) == 1 &&
		    strlen(serial) == 12) {
			fclose(file);
			return;
		}
	}

	if (file)
		fclose(file);

	// USB can be the only connection to the EV3, so it has to work anyway.
	warnx("%s: no serial number", BOARD_INFO);
	strcpy(serial, "000000000000");
}

// Makes a MAC address from the serial number with another first number. The
// second digit of it has to be 2 for "locally administered, unicast", so that
// the address cannot be the same as the one of another device.
static void write_mac(const char *path, const char *first, const char *serial)
{
	char mac[18];

	snprintf(mac, sizeof(mac), "%s:%.2s:%.2s:%.2s:%.2s:%.2s", first,
		 serial + 2, serial + 4, serial + 6, serial + 8, serial + 10);
	write_file(path, mac);
}

static bool is_up(void)
{
	char c;
	int fd = open("UDC", O_RDONLY | O_CLOEXEC);
	bool up;

	if (fd < 0)
		err(EXIT_FAILURE, "UDC");

	// It only has a newline if the gadget does not use a controller.
	up = read(fd, &c, 1) == 1 && c != '\n';
	close(fd);

	return up;
}

static void take_down(void)
{
	if (is_up())
		write_file("UDC", "");

	// This has to be in the reverse order.
	remove_link("os_desc/c.2");
	remove_link("configs/c.2/rndis.usb0");
	remove_link("configs/c.1/ecm.usb0");
	remove_dir("functions/rndis.usb0");
	remove_dir("functions/ecm.usb0");
	remove_dir("configs/c.2/strings/0x409");
	remove_dir("configs/c.2");
	remove_dir("configs/c.1/strings/0x409");
	remove_dir("configs/c.1");
	remove_dir("strings/0x409");
	remove_dir(GADGET);
}

static void bring_up(const char *udc)
{
	char serial[13];

	read_serial(serial);

	if (chdir(GADGET) == 0) {
		if (is_up())
			errx(EXIT_FAILURE, "already up");

		// left over from the last time
		take_down();
	}

	make_dir(GADGET);
	if (chdir(GADGET) < 0)
		err(EXIT_FAILURE, "%s", GADGET);

	write_file("bcdUSB", "0x0200"); // USB 2.0
	write_file("bDeviceClass", "2"); // communications, LEGO firmware has 0
	write_file("idVendor", "0x0694"); // LEGO Group
	write_file("idProduct", "0x0005"); // EV3
	// Computers remember what they know about a device. Increase this when
	// something changes here, so that they look at it again.
	write_file("bcdDevice", "0x3001");

	make_dir("strings/0x409"); // English (US)
	write_file("strings/0x409/manufacturer", "LEGO Group"); // as LEGO firmware
	write_file("strings/0x409/product", "EV3+ev3dev"); // LEGO firmware has "EV3"
	write_file("strings/0x409/serialnumber", serial);

	// The first configuration is CDC, for Linux and macOS.
	make_dir("configs/c.1");
	write_file("configs/c.1/bmAttributes", "0xC0"); // self powered
	write_file("configs/c.1/MaxPower", "1"); // mA
	make_dir("configs/c.1/strings/0x409");
	write_file("configs/c.1/strings/0x409/configuration", "CDC");

	make_dir("functions/ecm.usb0");
	write_mac("functions/ecm.usb0/dev_addr", "02", serial);
	write_mac("functions/ecm.usb0/host_addr", "12", serial);

	// The second one is RNDIS. Windows uses it because of os_desc.
	make_dir("configs/c.2");
	write_file("configs/c.2/bmAttributes", "0xC0");
	write_file("configs/c.2/MaxPower", "1");
	make_dir("configs/c.2/strings/0x409");
	write_file("configs/c.2/strings/0x409/configuration", "RNDIS");

	// By default, Windows 7 and later use the RNDIS 5.1 driver, which does not
	// work very well. These IDs from Microsoft select the RNDIS 6.0 driver.
	write_file("os_desc/use", "1");
	write_file("os_desc/b_vendor_code", "0xcd");
	write_file("os_desc/qw_sign", "MSFT100");

	make_dir("functions/rndis.usb0");
	write_mac("functions/rndis.usb0/dev_addr", "22", serial);
	write_mac("functions/rndis.usb0/host_addr", "32", serial);
	write_file("functions/rndis.usb0/os_desc/interface.rndis/compatible_id", "RNDIS");
	write_file("functions/rndis.usb0/os_desc/interface.rndis/sub_compatible_id", "5162001");

	make_link(GADGET "/functions/ecm.usb0", "configs/c.1/ecm.usb0");
	make_link(GADGET "/functions/rndis.usb0", "configs/c.2/rndis.usb0");
	make_link(GADGET "/configs/c.2", "os_desc/c.2");

	write_file("UDC", udc);
}

int main(int argc, char *argv[])
{
	if (argc == 3 && strcmp(argv[1], "up") == 0) {
		bring_up(argv[2]);
	} else if (argc == 2 && strcmp(argv[1], "down") == 0) {
		if (chdir(GADGET) < 0)
			err(EXIT_FAILURE, "%s", GADGET);
		take_down();
	} else {
		errx(EXIT_FAILURE, "usage: ev3-usb up <udc> | down");
	}

	return EXIT_SUCCESS;
}
