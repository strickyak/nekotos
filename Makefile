all: \
  BINARY \
  slides \
  for-16k-cocoio \
  for-16k-bonobo \
  ##
  # for-16k-bonobo-gomar

slides:
	( cd games/ ; sh mk-coco2-views.sh )

BINARY:
	make -C mcp/mcp-bonobo-only all

for-16k-cocoio:
	rm -rf build-$@/*
	mkdir -p build-$@
	sh create-submakefile.sh > build-$@/Makefile $@ \
        RAM_LIMIT=16384 NET_TYPE=cocoio
	make -C build-$@
	make -C build-$@ install-test98

POSTMORTEM ?= 1
CONSOLE_MIRROR ?= 1

for-16k-bonobo:
	rm -rf build-$@/*
	mkdir -p build-$@
	sh create-submakefile.sh > build-$@/Makefile $@ \
        RAM_LIMIT=16384 NET_TYPE=bonobo NET_PORT=0xff68 \
        POSTMORTEM=$(POSTMORTEM) CONSOLE_MIRROR=$(CONSOLE_MIRROR)
	make -C build-$@

for-16k-bonobo-gomar:
	rm -rf build-$@/*
	mkdir -p build-$@
	sh create-submakefile.sh > build-$@/Makefile $@ \
        RAM_LIMIT=16384 NET_TYPE=bonobo NET_PORT=0xff78
	make -C build-$@

clean:
	rm -rf build-*/
