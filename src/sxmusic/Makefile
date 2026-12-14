# sxmusic for ELKS: the Music Player (see sxmusic.c). Not part of the image:
# it goes in the Store's "music" package, so it is installed to $(SX_PKGBIN)
# (set by ../../build.sh), where tools/post-install.sh packs it.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

MWSRC = $(ELKS)/extapps/microwindows/src
CFLAGS += -DELKS=1 -DUNIX=1 -DNDEBUG=1 -I$(MWSRC)/include -I../sxdesk
LDFLAGS += -L$(MWSRC)/lib
LDLIBS += -lnano-X

all: sxmusic

sxmusic: sxmusic.o $(MWSRC)/lib/libnano-X.a
	$(LD) $(LDFLAGS) -o $@ sxmusic.o $(LDLIBS)

sxmusic.o: sxmusic.c ../sxdesk/sxopl.h ../sxdesk/sxpaint.h

install: sxmusic
	mkdir -p $(SX_PKGBIN)
	cp sxmusic $(SX_PKGBIN)/

clean:
	rm -f sxmusic *.o
