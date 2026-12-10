# sxdesk, the SX-ELKS desktop. Built by ../../build.sh with ELKS=<path to elks
# tree>, after Nano-X (extapps/microwindows) has been built.
# icons.h is made by gen_icons.py (needs Pillow) and is kept in git, so the
# build doesn't need Python. The same goes for earth.sxw, the wallpaper, made
# by mkwall.py from the Microwindows earth photo.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

MWSRC = $(ELKS)/extapps/microwindows/src
CFLAGS += -DELKS=1 -DUNIX=1 -DNDEBUG=1 -I$(MWSRC)/include
LDFLAGS += -L$(MWSRC)/lib
LDLIBS += -lnano-X

all: sxdesk

sxdesk.o: sxdesk.c icons.h

sxdesk: sxdesk.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxdesk.o $(LDLIBS)

install: sxdesk
	cp sxdesk $(ELKS)/elkscmd/rootfs_template/bin/
	mkdir -p $(ELKS)/elkscmd/rootfs_template/lib/sxdesk
	cp earth.sxw $(ELKS)/elkscmd/rootfs_template/lib/sxdesk/

clean:
	rm -f sxdesk *.o
