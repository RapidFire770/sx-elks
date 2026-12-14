# sxdesk, the SX-ELKS desktop, sxset, its Settings program, sxfiles, the
# file manager, sxstore, the software store, sxbackup, Backup, sxprint,
# Print, and sxfract, the Fractal demo of the 387. Built by ../../build.sh
# with ELKS=<path to elks tree>, after Nano-X (extapps/microwindows) is built.
# icons.h and fileicons.h are made by gen_icons.py (needs Pillow) and are
# kept in git, so the build doesn't need Python. The same goes for the
# wallpapers: earth.sxw, made by mkwall.py from the Microwindows earth
# photo, and mountains.sxw and logo.sxw, drawn by mkart.py.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

MWSRC = $(ELKS)/extapps/microwindows/src
CFLAGS += -DELKS=1 -DUNIX=1 -DNDEBUG=1 -I$(MWSRC)/include
LDFLAGS += -L$(MWSRC)/lib
LDLIBS += -lnano-X

WALLPAPERS = earth.sxw mountains.sxw logo.sxw

all: sxdesk sxset sxfiles sxstore sxfract sxbackup sxprint

sxdesk.o: sxdesk.c icons.h sxconf.h sxcpu.h sxcat.h sxopl.h

sxset.o: sxset.c sxconf.h sxopl.h sxradio.h

sxfiles.o: sxfiles.c fileicons.h sxopl.h sxusb.h

sxstore.o: sxstore.c fileicons.h sxcpu.h sxnet.h sxcat.h

sxfract.o: sxfract.c

sxbackup.o: sxbackup.c sxnet.h sxpaint.h sxusb.h sxradio.h

sxprint.o: sxprint.c sxnet.h sxpaint.h

sxdesk: sxdesk.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -maout-heap=12288 -o $@ sxdesk.o $(LDLIBS)

sxset: sxset.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxset.o $(LDLIBS)

sxfiles: sxfiles.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -maout-heap=4096 -maout-stack=4096 -o $@ sxfiles.o $(LDLIBS)

sxstore: sxstore.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -maout-heap=4096 -maout-stack=4096 -o $@ sxstore.o $(LDLIBS)

sxfract: sxfract.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxfract.o $(LDLIBS)

sxbackup: sxbackup.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -maout-heap=2048 -maout-stack=4096 -o $@ sxbackup.o $(LDLIBS)

sxprint: sxprint.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -maout-heap=2048 -maout-stack=4096 -o $@ sxprint.o $(LDLIBS)

install: sxdesk sxset sxfiles sxstore sxfract sxbackup sxprint
	cp sxdesk sxset sxfiles sxstore sxfract sxbackup sxprint $(ELKS)/elkscmd/rootfs_template/bin/
	mkdir -p $(ELKS)/elkscmd/rootfs_template/lib/sxdesk
	cp $(WALLPAPERS) $(ELKS)/elkscmd/rootfs_template/lib/sxdesk/

clean:
	rm -f sxdesk sxset sxfiles sxstore sxfract sxbackup sxprint *.o
