# usbinfo for ELKS: finds the CH375B USB chip and a USB stick in it.
# Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

all: usbinfo

usbinfo: usbinfo.o
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

install: usbinfo
	cp usbinfo $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f usbinfo *.o
