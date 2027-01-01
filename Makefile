.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error Please set DEVKITARM, e.g. export DEVKITARM=/opt/devkitpro/devkitARM)
endif
DEVKITPRO ?= /opt/devkitpro

TARGET     := PhoneOS3DS
APP_TITLE  := PhoneOS
APP_DESC   := Turn your 3DS into a phone
APP_AUTHOR := Kdyouno

SRC := $(wildcard source/*.c)
OBJ := $(patsubst source/%.c,build/%.o,$(SRC))

CC     := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH   := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -Wall -O2 -mword-relocations -ffunction-sections -fdata-sections $(ARCH) -std=gnu11 -D__3DS__ \
          -I$(DEVKITPRO)/libctru/include -I$(DEVKITPRO)/portlibs/3ds/include
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections \
           -L$(DEVKITPRO)/libctru/lib -L$(DEVKITPRO)/portlibs/3ds/lib
LIBS   := -lcitro2d -lcitro3d -lctru -lm

.PHONY: all cia clean
all: $(TARGET).3dsx

build:
	mkdir -p build

build/%.o: source/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJ)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(TARGET).smdh: meta/icon.png
	$(DEVKITPRO)/tools/bin/smdhtool --create "$(APP_TITLE)" "$(APP_DESC)" "$(APP_AUTHOR)" meta/icon.png $@

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=$(TARGET).smdh

# ---- CIA (needs `bannertool` and `makerom` on your PATH)
build/banner.bnr: meta/banner.png meta/audio.wav | build
	bannertool makebanner -i meta/banner.png -a meta/audio.wav -o $@

build/icon.icn: meta/icon.png | build
	bannertool makesmdh -s "$(APP_TITLE)" -l "$(APP_DESC)" -p "$(APP_AUTHOR)" -i meta/icon.png -o $@

cia: $(TARGET).elf build/banner.bnr build/icon.icn
	makerom -f cia -o $(TARGET).cia -elf $(TARGET).elf -rsf meta/app.rsf -icon build/icon.icn -banner build/banner.bnr -exefslogo -target t

clean:
	rm -rf build $(TARGET).elf $(TARGET).3dsx $(TARGET).smdh $(TARGET).cia
