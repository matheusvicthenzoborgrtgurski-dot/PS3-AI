.SUFFIXES:

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT to your installed PS3 SDK directory.")
endif

PREFIX      := ppu
TARGET      := PS3-AI.self
TITLE       := PS3 AI - Retro Assistant
APPID       := PS3AI0001
CONTENTID   := UP0001-$(APPID)_00-0000000000000000

CC          := $(PREFIX)-gcc
LD          := $(PREFIX)-gcc

CFLAGS      := -Wall -Wextra -O2 -std=gnu99 -I$(PSL1GHT)/ppu/include -Iinclude
LDFLAGS     := -L$(PSL1GHT)/ppu/lib -lrsx -lgcm_sys -lio -lnet -lsysmodule -lsysutil -lrt -llv2 -lm

MAKE_SELF   := make_self_npdrm

CFILES      := $(shell find source -name '*.c' -print)
OFILES      := $(CFILES:.c=.o)

.PHONY: all clean
all: $(TARGET)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

PS3-AI.elf: $(OFILES)
	$(LD) $(OFILES) $(LDFLAGS) -o $@

PS3-AI.self: PS3-AI.elf
	$(MAKE_SELF) PS3-AI.elf $@ $(CONTENTID)

clean:
	rm -f $(OFILES) PS3-AI.elf PS3-AI.self
