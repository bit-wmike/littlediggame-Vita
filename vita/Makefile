# Little Dig Game (PS Vita port) – build: make TARGET=host | make TARGET=vita vpk | make bot
TARGET ?= host
VERSION := $(shell cat VERSION)
SRC := src/app.c src/game.c src/story.c src/upgrades.c src/draw.c src/font.c src/audio.c src/stb_vorbis_impl.c
CFLAGS_COMMON := -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-format-truncation -DVERSION_STR=\"$(VERSION)\"

ifeq ($(TARGET),host)
BUILD ?= build/host
CC := gcc
CFLAGS := $(CFLAGS_COMMON) -g
OBJ := $(patsubst %.c,$(BUILD)/%.o,$(SRC) platform/host/main_host.c)
all: $(BUILD)/littledig_host
$(BUILD)/littledig_host: $(OBJ)
	$(CC) -o $@ $^ -lm
else
BUILD ?= build/vita
CC := arm-vita-eabi-gcc
CFLAGS := $(CFLAGS_COMMON) -g -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -DVITA
LIBS := -lvita2d -lSceDisplay_stub -lSceGxm_stub -lSceSysmodule_stub -lSceCtrl_stub -lSceTouch_stub \
        -lSceAudio_stub -lScePower_stub -lSceAppUtil_stub -lSceAppMgr_stub -lSceCommonDialog_stub \
        -lSceKernelThreadMgr_stub -lSceRtc_stub -lScePgf_stub -lSceLibKernel_stub -lSceIofilemgr_stub \
        -lpthread -lm -lc
OUT := $(BUILD)/littledig_vita.elf
OBJ := $(patsubst %.c,$(BUILD)/%.o,$(SRC) platform/vita/main_vita.c)
all: $(OUT)
$(OUT): $(OBJ)
	$(CC) -Wl,-q -T platform/vita/vita.ld -o $@ $^ $(LIBS)
include platform/vita/vpk.mk
endif

# headless bot: plays the whole game with the logic only
bot: build/bot
build/bot: tools/bot.c src/game.c src/story.c src/upgrades.c src/game.h
	@mkdir -p build
	gcc -O2 -g -Wall -o $@ tools/bot.c src/game.c src/story.c src/upgrades.c -lm

# sprite atlas from the original game's images (generated, not committed)
assets/atlas.raw src/atlas.h: tools/make_atlas.py
	python3 tools/make_atlas.py assets/atlas.raw src/atlas.h
$(OBJ): src/atlas.h $(wildcard src/*.h)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build
.PHONY: all clean bot vpk
