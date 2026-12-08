# fputest for ELKS. Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

all: fputest

fputest: fputest.o
	$(LD) $(LDFLAGS) -o $@ $^ $(LDLIBS)

install: fputest
	cp fputest $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f fputest *.o
