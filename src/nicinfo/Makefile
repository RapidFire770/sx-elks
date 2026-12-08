# nicinfo for ELKS. Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

all: nicinfo

nicinfo: nicinfo.o
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

install: nicinfo
	cp nicinfo $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f nicinfo *.o
