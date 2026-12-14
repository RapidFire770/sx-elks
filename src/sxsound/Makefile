# sxsound for ELKS: the FM sound chip from the shell (see sxsound.c).
# Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

CFLAGS += -I../sxdesk

all: sxsound

sxsound: sxsound.o
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

sxsound.o: sxsound.c ../sxdesk/sxopl.h

install: sxsound
	cp sxsound $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f sxsound *.o
