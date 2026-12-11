# nettime: set the clock from a web server's Date: header (see nettime.c).
# Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

CFLAGS += -DELKS=1

all: nettime

nettime: nettime.o
	$(LD) $(LDFLAGS) -maout-heap=1024 -maout-stack=2048 -o $@ $^ $(LDLIBS)

install: nettime
	cp nettime $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f nettime *.o
