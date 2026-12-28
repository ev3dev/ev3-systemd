ev3-systemd
===========

Debian package to provide systemd unit files and udev rules for ev3dev running
on LEGO MINDSTORMS EV3 hardware.

Order of the startup
--------------------

Setting up devices with udev takes most of the time while the EV3 starts. This
package splits it up, so that programs can start as early as possible:

1. `systemd-udev-trigger.service` only announces the devices that brickman needs.
2. `brickman.service` starts.
3. `ev3-udev-trigger.service` announces motors and sensors and waits for them.
4. `ev3-udev-trigger-rest.service` announces everything else. USB networking,
   connman and Avahi start at the same time.

This needs brickman 0.12 or later, which tells systemd when brickman is on the
screen. With older versions, step 3 starts too early.
