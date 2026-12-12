# PS3-AI - native PSL1GHT build.
ifneq ($(strip $(PSL1GHT)),)
else ifneq ($(strip $(PS3DEV)),)
export PSL1GHT := $(PS3DEV)
else
$(error "Set PSL1GHT (and PS3DEV) to your ps3dev installation")
endif

TARGET    := PS3-AI
TITLE     := PS3 AI
APPID     := PS3AI0001
CONTENTID := UP0001-$(APPID)_00-0000000000000000
ICON0     := $(PS3DEV)/bin/ICON0.PNG
SFOXML    := $(PS3DEV)/bin/sfo.xml
BUILDDIR  := build

OFILES := \
    source/audio_player.o \
    source/main.o \
    source/app_state.o \
    source/assistant.o \
    source/bridge_client.o \
    source/chat.o \
    source/commands.o \
    source/controller.o \
    source/keyboard_input.o \
    source/mouse_input.o \
    source/plugin_storage.o \
    source/rsx_renderer.o

# Workflow stages public assets and the private PS3-AI.CFG under this directory.
# PSL1GHT copies its contents to the PKG root, preserving USRDIR/PS3-AI.CFG.
PKGFILES := build/package-files

CFLAGS  = -O2 -g -Wall -Wextra -std=gnu99 -mcpu=cell $(MACHDEP) $(LIBPSL1GHT_INC) -I$(PS3DEV)/portlibs/ppu/include -Iinclude
LDFLAGS = $(MACHDEP) $(LIBPSL1GHT_LIB) -L$(PS3DEV)/portlibs/ppu/lib -Wl,-Map,$(TARGET).map
LIBS := -laudio -lnet -lgcm_sys -lrsx -lsysutil -lio -lsysmodule -lrt -llv2 -lm

include $(PSL1GHT)/ppu_rules
export LD := $(CC)

.PHONY: all pkg dist clean
all: pkg
pkg: $(TARGET).pkg

dist: pkg
	@mkdir -p dist
	@cp -f $(TARGET).gnpdrm.pkg dist/PS3-AI.pkg
	@cp -f $(TARGET).pkg dist/PS3-AI-debug.pkg
	@cd dist && sha256sum *.pkg > SHA256SUMS.txt
	@ls -l dist

clean:
	@rm -rf build dist $(TARGET).elf $(TARGET).self $(TARGET).fake.self \
	        $(TARGET).pkg $(TARGET).gnpdrm.pkg $(TARGET).map source/*.o source/*.d
