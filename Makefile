DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS := -std=gnu++17 $(ARCH) -O2 -g -Wall -Wextra -mword-relocations -ffunction-sections \
          -D__3DS__ -I$(DEVKITPRO)/libctru/include
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
CXXFLAGS += -isystem $(PORTLIBS)/include
LDFLAGS := -specs=3dsx.specs -L$(PORTLIBS)/lib -L$(DEVKITPRO)/libctru/lib

.PHONY: all deploy clean test test-images
all: circleclick.3dsx

APP_SOURCES := $(wildcard source/*.cpp source/*/*.cpp)
HOST_SOURCES := $(wildcard source/beatmap/*.cpp source/gameplay/*.cpp source/storage/*.cpp source/wireless/*.cpp) source/core/Menu.cpp \
                source/core/StorageView.cpp source/core/StorageController.cpp source/graphics/ArtworkCache.cpp source/graphics/TextureStore.cpp \
                source/audio/Playback.cpp source/audio/Mp3Decoder.cpp source/audio/MenuMusic.cpp source/audio/CustomSamples.cpp source/input/Controls.cpp source/input/Calibration.cpp source/input/MenuPad.cpp \
                source/graphics/ArtworkQueue.cpp source/graphics/HomeStereo.cpp source/graphics/RecordMesh.cpp source/graphics/FrameStats.cpp source/graphics/HitArt.cpp \
                $(filter-out tests/images.cpp tests/server.cpp,$(wildcard tests/*.cpp))
APP_OBJECTS := $(APP_SOURCES:%.cpp=build/3ds/%.o)
APP_OBJECTS += build/3ds/home_shader.o
CIA_OBJECTS := $(APP_OBJECTS:build/3ds/source/main.o=build/3ds/source/main-cia.o)
HOST_OBJECTS := $(HOST_SOURCES:%.cpp=build/host/%.o)
COMPILE_FLAGS := -Isource -MMD -MP
ARM_CXX := $(DEVKITARM)/bin/arm-none-eabi-g++
LIBS := -lvorbisidec -logg -ljpeg -lpng -lz -lcitro2d -lcitro3d -lctru -lm

-include .env

# BENCHMARK=1 shows the video benchmark on the console and in the browser.
BENCHMARK ?=
CXXFLAGS += $(if $(BENCHMARK),-DCIRCLECLICK_BENCHMARK)
.PHONY: check-benchmark
build/benchmark.flag: check-benchmark
	@mkdir -p $(@D)
	@echo '$(BENCHMARK)' | cmp -s - $@ || echo '$(BENCHMARK)' > $@
build/3ds/source/core/Application.o build/3ds/source/core/Menu.o build/3ds/source/graphics/MenuRenderer.o: build/benchmark.flag

deploy: circleclick.3dsx
	$(DEVKITPRO)/tools/bin/3dslink $(if $(DS_IP),-a $(DS_IP)) $<

ROMFS := build/romfs
EMXX ?= $(if $(wildcard build/emsdk/upstream/emscripten/em++),build/emsdk/upstream/emscripten/em++,em++)
WASM_SOURCES := wasm/Importer.cpp wasm/Video.cpp source/storage/Import.cpp source/storage/Files.cpp source/beatmap/Beatmap.cpp \
                source/beatmap/BeatmapParser.cpp source/gameplay/Slider.cpp source/gameplay/Difficulty.cpp
WEB_FILES := index.html style.css app.js worker.js logo.png
WEB_TARGETS := $(ROMFS)/web/index.html $(ROMFS)/web/importer.js $(ROMFS)/web/decoder.js

# Each compiler produces multiple files. Repair partial builds on older Make versions too.
.PHONY: missing-web-output
ifneq ($(words $(wildcard $(addprefix $(ROMFS)/web/,$(WEB_FILES)))),$(words $(WEB_FILES)))
$(ROMFS)/web/index.html: missing-web-output
endif
ifeq ($(wildcard $(ROMFS)/web/importer.wasm),)
$(ROMFS)/web/importer.js: missing-web-output
endif
ifeq ($(wildcard $(ROMFS)/web/decoder.wasm.gz),)
$(ROMFS)/web/decoder.js: missing-web-output
endif

.PHONY: web test-web manager
web: $(WEB_TARGETS)

web/node_modules/.installed: web/package.json web/package-lock.json
	npm --prefix web ci --ignore-scripts --no-audit --no-fund
	touch $@

$(ROMFS)/web/index.html: web/node_modules/.installed web/build.mjs $(wildcard web/*.ts web/*.css web/*.html web/public/*) web/tsconfig.json Makefile build/benchmark.flag
	BENCHMARK=$(BENCHMARK) npm --prefix web run build
	mkdir -p $(@D)
	cp $(addprefix build/web/,$(WEB_FILES)) $(@D)/

$(ROMFS)/web/importer.js: $(WASM_SOURCES) $(wildcard source/storage/*.hpp source/beatmap/*.hpp source/gameplay/*.hpp) Makefile
	mkdir -p $(@D)
	$(EMXX) -std=c++17 -Oz -Isource $(WASM_SOURCES) --use-port=zlib --no-entry \
		-sMODULARIZE=1 -sEXPORT_NAME=createImporter -sEXPORTED_FUNCTIONS=_cc_prepare,_cc_pixels,_cc_encode \
		-sEXPORTED_RUNTIME_METHODS=FS,ccall,HEAPU8 -sFORCE_FILESYSTEM=1 -sALLOW_MEMORY_GROWTH=1 \
		-sENVIRONMENT=worker,node -o $@

# FFmpeg takes minutes to compile, so it rebuilds only when its script changes.
FFMPEG_DIR := build/ffmpeg-wasm
FFMPEG := $(FFMPEG_DIR)/ffmpeg-7.1.1
$(FFMPEG_DIR)/.built: wasm/build_ffmpeg.sh
	EMXX="$(EMXX)" sh $< $(FFMPEG_DIR)

$(ROMFS)/web/decoder.js: wasm/Decoder.cpp wasm/Video.cpp $(FFMPEG_DIR)/.built Makefile
	mkdir -p $(@D) build/web-decoder
	$(EMXX) -std=c++17 -O3 -msimd128 -I$(FFMPEG) wasm/Decoder.cpp wasm/Video.cpp \
		$(addprefix $(FFMPEG)/,libavcodec/aom_film_grain.o libavformat/libavformat.a libavcodec/libavcodec.a \
		libswscale/libswscale.a libavutil/libavutil.a) --no-entry -sSTACK_SIZE=1048576 \
		-sMODULARIZE=1 -sEXPORT_NAME=createDecoder -sEXPORTED_FUNCTIONS=_cc_open,_cc_frame,_malloc \
		-sEXPORTED_RUNTIME_METHODS=HEAPU8 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=worker,node \
		-sFILESYSTEM=0 -sINCOMING_MODULE_JS_API=wasmBinary -o build/web-decoder/decoder.js
	gzip -9nc build/web-decoder/decoder.wasm > $(@D)/decoder.wasm.gz
	cp build/web-decoder/decoder.js $@

test-web: web
	node wasm/test_importer.cjs $(ROMFS)/web/importer.js
	node web/test-worker.cjs
	node web/test-video.mjs

manager: web build/manager-host
	./build/manager-host

build/manager-host: build/host/tools/manager.o $(filter-out build/host/tests/%,$(HOST_OBJECTS))
	$(CXX) $^ -o $@ -pthread -lz

-include build/host/tools/manager.d

HOME_LAYERS := assets/stereo/sky.png assets/stereo/city.png assets/stereo/rail.png \
               assets/stereo/blossoms.png assets/stereo/wordmark.png assets/stereo/vinyl.png
ROMFS_TARGETS := $(ROMFS)/menu.t3x $(ROMFS)/home.t3x $(ROMFS)/menu.bcfnt $(ROMFS)/OFL.txt $(ROMFS)/NOTICES.txt $(WEB_TARGETS)

circleclick.3dsx: build/circleclick.elf build/circleclick.smdh $(ROMFS_TARGETS)
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=build/circleclick.smdh --romfs=$(ROMFS)

CIA_DIR := build/packaging
CIA_TOOLS := tools/packaging
DEFAULT_BANNER := $(CIA_TOOLS)/circleclick.bnr
CIA_BANNER ?= $(DEFAULT_BANNER)
BANNERTOOL ?= $(if $(wildcard build/toolchain/bannertool),build/toolchain/bannertool,bannertool)
LOCAL_MAKEROM := build/toolchain/makerom-589bdf1
MAKEROM ?= $(LOCAL_MAKEROM)
MAGICK ?= magick

GDB_PORT ?= 4000

# Rebuilding on attach could replace the symbols for the installed CIA.
.PHONY: gdb-cia
gdb-cia:
	@test -n "$(DS_IP)" || { echo "Set DS_IP in .env or on the make command line."; exit 1; }
	@test -f build/circleclick-cia.elf || { echo "Build and install the matching CIA first (make cia)."; exit 1; }
	"$(DEVKITARM)/bin/arm-none-eabi-gdb" build/circleclick-cia.elf -ex "target remote $(DS_IP):$(GDB_PORT)"

.PHONY: cia test-cia banner makerom
makerom: $(LOCAL_MAKEROM)

$(LOCAL_MAKEROM): $(CIA_TOOLS)/build_makerom.sh
	sh $< $@

ifeq ($(MAKEROM),$(LOCAL_MAKEROM))
cia: | $(LOCAL_MAKEROM)
endif

cia: build/circleclick-cia.elf build/circleclick.smdh $(ROMFS_TARGETS) $(CIA_BANNER) $(CIA_TOOLS)/circleclick.lz11
	mkdir -p $(CIA_DIR)
	cat $(CIA_TOOLS)/circleclick.rsf > $(CIA_DIR)/circleclick.rsf
	printf '\nRomFs:\n  RootPath: "%s"\n' "$(ROMFS)" >> $(CIA_DIR)/circleclick.rsf
	version=$$(node $(CIA_TOOLS)/version.mjs --cia) && \
	"$(MAKEROM)" -f cia -target t -ver "$$version" -o $(CIA_DIR)/circleclick.tmp.cia -elf $< \
		-rsf $(CIA_DIR)/circleclick.rsf \
		-icon build/circleclick.smdh -banner "$(CIA_BANNER)" -logo $(CIA_TOOLS)/circleclick.lz11
	mv $(CIA_DIR)/circleclick.tmp.cia $(CIA_DIR)/circleclick.cia

.PHONY: deploy-cia
deploy-cia: cia
	@test -n "$(DS_IP)" || { echo "Set DS_IP in .env or on the make command line."; exit 1; }
	@curl -fsS --connect-timeout 5 --max-time 90 --ftp-create-dirs \
		-T "$(CIA_DIR)/circleclick.cia" "ftp://$(DS_IP):5000/cias/circleclick.cia"
	@echo "Uploaded /cias/circleclick.cia. Install it with FBI."

test-cia: cia
	node $(CIA_TOOLS)/verify_cia.mjs $(CIA_DIR)/circleclick.cia \
		build/circleclick.smdh "$(CIA_BANNER)" "$(ROMFS)" \
		$(if $(filter $(DEFAULT_BANNER) $(CIA_DIR)/banner.bnr,$(CIA_BANNER)),--animated)

# Keep the checked-in banner independent of the artwork timestamps on checkout.
banner: $(CIA_DIR)/banner.bnr
	cp $< $(DEFAULT_BANNER)

$(CIA_DIR)/banner.bnr: $(CIA_DIR)/banner.cgfx $(CIA_DIR)/banner.wav
	"$(BANNERTOOL)" makebanner -ci $< -a $(CIA_DIR)/banner.wav -o $@.tmp
	mv $@.tmp $@

$(CIA_DIR)/banner.cgfx: $(CIA_DIR)/banner-flat.bnr $(CIA_TOOLS)/animate_banner.mjs
	node $(CIA_TOOLS)/animate_banner.mjs $< $@.tmp
	mv $@.tmp $@

$(CIA_DIR)/banner.png: assets/stereo/vinyl.png assets/stereo/wordmark.png Makefile
	mkdir -p $(@D)
	$(MAGICK) -size 256x128 xc:none -fill black -draw 'roundrectangle 2,18 253,109 20,20' \
		\( assets/stereo/vinyl.png -resize 62x \) -geometry +13+39 -composite \
		\( assets/stereo/wordmark.png -resize 162x \) -geometry +81+49 -composite \
		-strip PNG32:$@

$(CIA_DIR)/banner-flat.bnr: $(CIA_DIR)/banner.png $(CIA_DIR)/banner.wav
	"$(BANNERTOOL)" makebanner -i $< -a $(CIA_DIR)/banner.wav -o $@.tmp
	mv $@.tmp $@

$(CIA_DIR)/banner.wav: $(CIA_TOOLS)/banner_audio.mjs
	mkdir -p $(@D)
	node $< $@.tmp
	mv $@.tmp $@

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

$(ROMFS)/NOTICES.txt: LICENSE THIRD_PARTY_NOTICES.md docs/runtime-notices.txt
	mkdir -p $(@D)
	cat $^ > $@

$(ROMFS)/OFL.txt: assets/OFL.txt
	mkdir -p $(@D)
	cp $< $@

build/circleclick.elf: $(APP_OBJECTS)
build/circleclick-cia.elf: $(CIA_OBJECTS)
build/circleclick.elf build/circleclick-cia.elf:
	$(ARM_CXX) $(ARCH) $(LDFLAGS) $^ -o $@ $(LIBS)

build/3ds/home_shader.o: source/graphics/home.v.pica Makefile
	mkdir -p $(@D)
	$(DEVKITPRO)/tools/bin/picasso -o $(@D)/home.shbin $<
	$(DEVKITPRO)/tools/bin/bin2s -a 4 $(@D)/home.shbin > $(@D)/home.S
	$(ARM_CXX) $(ARCH) -c $(@D)/home.S -o $@

build/AppVersion.hpp: VERSION $(CIA_TOOLS)/version.mjs
	mkdir -p $(@D)
	node $(CIA_TOOLS)/version.mjs --header > $@.tmp
	mv $@.tmp $@

build/3ds/source/graphics/MenuRenderer.o: build/AppVersion.hpp
build/3ds/source/graphics/MenuRenderer.o: CXXFLAGS += -Ibuild

build/3ds/source/main-cia.o: source/main.cpp Makefile
	mkdir -p $(@D)
	$(ARM_CXX) $(CXXFLAGS) $(COMPILE_FLAGS) -DCIRCLECLICK_CIA -c $< -o $@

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
                  source/graphics/ArtworkCache.hpp source/storage/CacheBudget.hpp \
                  source/storage/Files.cpp source/storage/Files.hpp Makefile
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Isource $(IMAGE_FLAGS) $(filter %.cpp %.o,$^) -o $@ -ljpeg -lpng -lz

build/gameplay-test: $(HOST_OBJECTS)
	$(CXX) $^ -o $@ -pthread -lz

build/host/%.o: %.cpp Makefile
	mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror -pthread -Itests/vendor $(COMPILE_FLAGS) -c $< -o $@

-include build/3ds/source/main-cia.d
-include $(APP_OBJECTS:.o=.d) $(HOST_OBJECTS:.o=.d) build/host/tests/images.d build/host/tests/server.d

clean:
	rm -f build/AppVersion.hpp build/AppVersion.hpp.tmp
	rm -rf build/3ds build/host build/web build/manager-host $(ROMFS)
	rm -f build/menu-glyphs.txt build/circleclick.smdh build/image-test
	rm -f build/circleclick.elf build/circleclick-cia.elf build/gameplay-test build/server-test circleclick.3dsx
	rm -f $(CIA_DIR)/banner.bnr $(CIA_DIR)/banner.cgfx $(CIA_DIR)/banner-flat.bnr $(CIA_DIR)/banner.png \
	      $(CIA_DIR)/banner.wav $(CIA_DIR)/circleclick.rsf \
	      $(CIA_DIR)/circleclick.cia $(CIA_DIR)/circleclick.tmp.cia
