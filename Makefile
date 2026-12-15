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

APP_SOURCES := $(wildcard source/*.cpp source/*/*.cpp)
HOST_SOURCES := $(wildcard source/beatmap/*.cpp source/gameplay/*.cpp) \
                source/audio/Playback.cpp source/input/Controls.cpp tests/practice.cpp
APP_OBJECTS := $(APP_SOURCES:%.cpp=build/3ds/%.o)
HOST_OBJECTS := $(HOST_SOURCES:%.cpp=build/host/%.o)
COMPILE_FLAGS := -Isource -MMD -MP
ARM_CXX := $(DEVKITARM)/bin/arm-none-eabi-g++
LIBS := -lmpg123 -lvorbisidec -logg -lcitro2d -lcitro3d -lctru -lm

-include .env

deploy: circleclick.3dsx
	$(DEVKITPRO)/tools/bin/3dslink $(if $(DS_IP),-a $(DS_IP)) $<

circleclick.3dsx: build/circleclick.elf
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@

build/circleclick.elf: $(APP_OBJECTS)
	$(ARM_CXX) $(ARCH) $(LDFLAGS) $^ -o $@ $(LIBS)

build/3ds/%.o: %.cpp Makefile
	mkdir -p $(@D)
	$(ARM_CXX) $(CXXFLAGS) $(COMPILE_FLAGS) -c $< -o $@

test: build/practice-test
	./build/practice-test

build/practice-test: $(HOST_OBJECTS)
	$(CXX) $^ -o $@

build/host/%.o: %.cpp Makefile
	mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror $(COMPILE_FLAGS) -c $< -o $@

-include $(APP_OBJECTS:.o=.d) $(HOST_OBJECTS:.o=.d)

clean:
	rm -rf build/3ds build/host
	rm -f build/circleclick.elf build/practice-test circleclick.3dsx
