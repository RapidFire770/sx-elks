# sxpkg: install programs on the data partition /data (see sxpkg.c).
# Built by ../../build.sh with ELKS=<path to elks tree>.
BASEDIR = $(ELKS)/elkscmd
include $(BASEDIR)/Makefile-rules

CFLAGS += -DELKS=1

all: sxpkg

sxpkg: sxpkg.o
	$(LD) $(LDFLAGS) -maout-heap=4096 -maout-stack=3072 -o $@ $^ $(LDLIBS)

install: sxpkg
	cp sxpkg $(ELKS)/elkscmd/rootfs_template/bin/

clean:
	rm -f sxpkg *.o
