DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS := -std=gnu++17 $(ARCH) -O2 -Wall -Wextra -mword-relocations -ffunction-sections \
          -D__3DS__ -I$(DEVKITPRO)/libctru/include
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
CXXFLAGS += -isystem $(PORTLIBS)/include
LDFLAGS := -specs=3dsx.specs -L$(PORTLIBS)/lib -L$(DEVKITPRO)/libctru/lib

.PHONY: all deploy clean test
all: circleclick.3dsx

build/circleclick.elf build/practice-test: source/beatmap.hpp

-include .env

deploy: circleclick.3dsx
	$(DEVKITPRO)/tools/bin/3dslink $(if $(DS_IP),-a $(DS_IP)) $<

circleclick.3dsx: build/circleclick.elf
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@

build/circleclick.elf: source/main.cpp source/practice.hpp source/controls.hpp source/rhythm.hpp source/metronome.hpp source/music.hpp source/playback.hpp Makefile
	mkdir -p build
	$(DEVKITARM)/bin/arm-none-eabi-g++ $(CXXFLAGS) $(LDFLAGS) $< -o $@ -lmpg123 -lvorbisidec -logg -lcitro2d -lcitro3d -lctru -lm

test: build/practice-test
	./build/practice-test

build/practice-test: tests/practice.cpp source/practice.hpp source/controls.hpp source/rhythm.hpp source/playback.hpp Makefile
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Isource $< -o $@

clean:
	rm -f build/circleclick.elf build/practice-test circleclick.3dsx
