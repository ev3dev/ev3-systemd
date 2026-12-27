CFLAGS ?= -O2 -g
CFLAGS += -Wall -Wextra

all: out/ev3-usb

out/%: src/%.c
	mkdir -p out
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $<

install: all
	install -D -m 755 out/ev3-usb $(DESTDIR)/usr/libexec/ev3-usb

clean:
	rm -rf out

.PHONY: all install clean
