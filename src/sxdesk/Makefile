# sxdesk, the SX-ELKS desktop, and sxset, its Settings program. Built by
# ../../build.sh with ELKS=<path to elks tree>, after Nano-X
# (extapps/microwindows) has been built.
# icons.h is made by gen_icons.py (needs Pillow) and is kept in git, so the
# build doesn't need Python. The same goes for the wallpapers: earth.sxw,
# made by mkwall.py from the Microwindows earth photo, and mountains.sxw
# and logo.sxw, drawn by mkart.py.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

MWSRC = $(ELKS)/extapps/microwindows/src
CFLAGS += -DELKS=1 -DUNIX=1 -DNDEBUG=1 -I$(MWSRC)/include
LDFLAGS += -L$(MWSRC)/lib
LDLIBS += -lnano-X

WALLPAPERS = earth.sxw mountains.sxw logo.sxw

all: sxdesk sxset

sxdesk.o: sxdesk.c icons.h sxconf.h

sxset.o: sxset.c sxconf.h

sxdesk: sxdesk.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxdesk.o $(LDLIBS)

sxset: sxset.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxset.o $(LDLIBS)

install: sxdesk sxset
	cp sxdesk sxset $(ELKS)/elkscmd/rootfs_template/bin/
	mkdir -p $(ELKS)/elkscmd/rootfs_template/lib/sxdesk
	cp $(WALLPAPERS) $(ELKS)/elkscmd/rootfs_template/lib/sxdesk/

clean:
	rm -f sxdesk sxset *.o
