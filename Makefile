CC      ?= gcc
CFLAGS  ?= -O2 -static -Wall
VERSION ?= 1.0

all: module/hdapoke tone

module/hdapoke: hdapoke.c
	$(CC) $(CFLAGS) -o $@ $<

tone: tone.c
	$(CC) $(CFLAGS) -o $@ $< -lm

# KernelSU/Magisk module zip, layout: module.prop at the zip root.
release: all
	python3 tools/make_release.py $(VERSION)

clean:
	rm -f tone dist/*.zip

.PHONY: all release clean
