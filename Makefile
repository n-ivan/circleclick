DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS := -std=gnu++17 $(ARCH) -O2 -Wall -Wextra -mword-relocations -ffunction-sections \
          -D__3DS__ -I$(DEVKITPRO)/libctru/include
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
CXXFLAGS += -isystem $(PORTLIBS)/include
LDFLAGS := -specs=3dsx.specs -L$(PORTLIBS)/lib -L$(DEVKITPRO)/libctru/lib

.PHONY: all deploy clean test test-images
all: circleclick.3dsx

APP_SOURCES := $(wildcard source/*.cpp source/*/*.cpp)
HOST_SOURCES := $(wildcard source/beatmap/*.cpp source/gameplay/*.cpp source/storage/*.cpp source/wireless/*.cpp) source/core/Menu.cpp source/core/Profile.cpp \
                source/core/Storage.cpp source/core/StorageView.cpp source/graphics/ArtworkCache.cpp source/graphics/TextureStore.cpp \
                source/audio/Playback.cpp source/audio/MenuMusic.cpp source/audio/CustomSamples.cpp source/input/Controls.cpp source/input/Calibration.cpp source/input/MenuPad.cpp \
                source/graphics/ArtworkQueue.cpp source/graphics/HomeStereo.cpp source/graphics/RecordMesh.cpp source/graphics/FrameStats.cpp source/graphics/HitArt.cpp \
                $(filter-out tests/images.cpp tests/server.cpp,$(wildcard tests/*.cpp))
APP_OBJECTS := $(APP_SOURCES:%.cpp=build/3ds/%.o)
APP_OBJECTS += build/3ds/home_shader.o
HOST_OBJECTS := $(HOST_SOURCES:%.cpp=build/host/%.o)
COMPILE_FLAGS := -Isource -MMD -MP
ARM_CXX := $(DEVKITARM)/bin/arm-none-eabi-g++
LIBS := -lmpg123 -lvorbisidec -logg -ljpeg -lpng -lz -lcitro2d -lcitro3d -lctru -lm

-include .env

deploy: circleclick.3dsx
	$(DEVKITPRO)/tools/bin/3dslink $(if $(DS_IP),-a $(DS_IP)) $<

ROMFS := build/romfs

HOME_LAYERS := assets/stereo/sky.png assets/stereo/city.png assets/stereo/rail.png \
               assets/stereo/blossoms.png assets/stereo/wordmark.png assets/stereo/vinyl.png
circleclick.3dsx: build/circleclick.elf build/circleclick.smdh $(ROMFS)/menu.t3x $(ROMFS)/home.t3x $(ROMFS)/menu.bcfnt $(ROMFS)/OFL.txt
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=build/circleclick.smdh --romfs=$(ROMFS)

build/circleclick.smdh: assets/icon.png Makefile
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/smdhtool --create CircleClick "Dual-screen rhythm game" CircleClick $< $@

$(ROMFS)/menu.t3x: assets/title.png assets/ocean.png Makefile
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/tex3ds --atlas -f rgb565 -z auto -o $@ $(filter %.png,$^)

$(ROMFS)/home.t3x: $(HOME_LAYERS) Makefile
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/tex3ds --atlas -f rgba8 -z auto -o $@ $(filter %.png,$^)

$(ROMFS)/menu.bcfnt: assets/Lato-BlackItalic.ttf Makefile
	mkdir -p $(@D)
	seq 32 126 > build/menu-glyphs.txt
	$(DEVKITPRO)/tools/bin/mkbcfnt -s 26 -w build/menu-glyphs.txt -o $@ $<

$(ROMFS)/OFL.txt: assets/OFL.txt
	mkdir -p $(@D)
	cp $< $@

build/circleclick.elf: $(APP_OBJECTS)
	$(ARM_CXX) $(ARCH) $(LDFLAGS) $^ -o $@ $(LIBS)

build/3ds/home_shader.o: source/graphics/home.v.pica Makefile
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/picasso -o $(@D)/home.shbin $<
	$(DEVKITPRO)/tools/bin/bin2s -a 4 $(@D)/home.shbin > $(@D)/home.S
	$(ARM_CXX) $(ARCH) -c $(@D)/home.S -o $@

build/3ds/%.o: %.cpp Makefile
	mkdir -p $(@D)
	$(ARM_CXX) $(CXXFLAGS) $(COMPILE_FLAGS) -c $< -o $@

test: build/gameplay-test build/server-test
	./build/gameplay-test $(TEST_ARGS)
	./build/server-test $(TEST_ARGS)

build/server-test: build/host/tests/main.o build/host/tests/server.o build/host/source/wireless/Server.o
	$(CXX) $^ -o $@ -pthread

test-images: build/image-test
	./build/image-test $(TEST_ARGS) assets/title.png assets/ocean.png $(HOME_LAYERS) $(IMAGE_FILES)

build/image-test: build/host/tests/main.o build/host/tests/images.o build/host/source/input/Controls.o \
                  source/graphics/Image.cpp source/graphics/Image.hpp \
                  source/graphics/TextureStore.cpp source/graphics/TextureStore.hpp source/graphics/ArtworkCache.cpp \
                  source/graphics/ArtworkCache.hpp source/graphics/CacheBudget.hpp Makefile
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Isource $(IMAGE_FLAGS) $(filter %.cpp %.o,$^) -o $@ -ljpeg -lpng -lz

build/gameplay-test: $(HOST_OBJECTS)
	$(CXX) $^ -o $@ -pthread -lz

build/host/%.o: %.cpp Makefile
	mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror -pthread -Itests/vendor $(COMPILE_FLAGS) -c $< -o $@

-include $(APP_OBJECTS:.o=.d) $(HOST_OBJECTS:.o=.d) build/host/tests/images.d build/host/tests/server.d

clean:
	rm -rf build/3ds build/host $(ROMFS)
	rm -f build/menu-glyphs.txt build/circleclick.smdh build/image-test
	rm -f build/circleclick.elf build/gameplay-test build/server-test circleclick.3dsx
