KDIR ?= /lib/modules/$(shell uname -r)/build
DTBOS := ../overlays/respeaker-2mic.dtbo

all: modules dtbos

modules:
	$(MAKE) -C $(KDIR) M=$(CURDIR) W=1 modules

dtbos: $(DTBOS)

../overlays/%.dtbo: ../overlays/%-overlay.dts
	dtc -@ -q -I dts -O dtb -o $@ $<

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -f $(DTBOS)

.PHONY: all modules dtbos clean
