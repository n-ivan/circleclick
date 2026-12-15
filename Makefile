DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := $(ARCH) -O2 -Wall -Wextra -mword-relocations -ffunction-sections \
          -D__3DS__ -I$(DEVKITPRO)/libctru/include
LDFLAGS := -specs=3dsx.specs -L$(DEVKITPRO)/libctru/lib

.PHONY: all deploy clean
all: circleclick.3dsx

-include .env

deploy: circleclick.3dsx
	$(DEVKITPRO)/tools/bin/3dslink $(if $(DS_IP),-a $(DS_IP)) $<

circleclick.3dsx: build/circleclick.elf
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@

build/circleclick.elf: source/main.c Makefile
	mkdir -p build
	$(DEVKITARM)/bin/arm-none-eabi-gcc $(CFLAGS) $(LDFLAGS) $< -o $@ -lctru -lm

clean:
	rm -f build/circleclick.elf circleclick.3dsx
