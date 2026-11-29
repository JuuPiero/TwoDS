#---------------------------------------------------------------------------------
# Shared Makefile for the TwoDS examples. An example's Makefile only does:
#     include $(abspath $(dir $(firstword $(MAKEFILE_LIST)))/../common.mk)
# Sources: source/*.cpp. romfs/ is generated: ASSETS (paths under TwoDS/assets/) are copied into it,
# T3X (PNGs under TwoDS/assets/) are converted with tex3ds (rgba8), and data/ (optional) is copied.
# OPENGL3DS = Opengl3DS checkout (default ../Opengl3DS next to TwoDS).
#---------------------------------------------------------------------------------
.SUFFIXES:

TWODS     := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
OPENGL3DS ?= $(abspath $(TWODS)/../Opengl3DS)

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET   := $(notdir $(CURDIR))
BUILD    := build
SOURCES  := source
INCLUDES := include
ASSETS   ?=
T3X      ?=
ROMFS    := $(if $(strip $(ASSETS)$(T3X)$(wildcard $(CURDIR)/data)),romfs,)
APP_TITLE       ?= TwoDS $(TARGET)
APP_DESCRIPTION ?= pixi.js-like 2D for the 3DS
APP_AUTHOR      ?= TwoDS

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections -ffast-math $(ARCH)
CFLAGS   += $(INCLUDE) -D__3DS__
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)

LIBS     := -ltwods -lopengl3ds_noglsl -lcitro3d -lctru -lm

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CPPFILES  := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))

export LD := $(CXX)
export OFILES   := $(CPPFILES:.cpp=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) -I$(TWODS)/include \
                   -I$(OPENGL3DS)/include $(foreach dir,$(CTRULIB),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := -L$(TWODS)/lib -L$(OPENGL3DS)/lib $(foreach dir,$(CTRULIB),-L$(dir)/lib)
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
ifneq ($(ROMFS),)
export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif
export APP_ICON := $(DEVKITPRO)/libctru/default_icon.png

.PHONY: all clean $(BUILD)

all: $(BUILD) $(if $(ROMFS),romfs-assets,)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

.PHONY: romfs-assets
romfs-assets:
	@mkdir -p romfs
	@for a in $(ASSETS); do cp -u $(TWODS)/assets/$$a romfs/; done
	@for t in $(T3X); do o=romfs/$$(basename $$t .png).t3x; [ $$o -nt $(TWODS)/assets/$$t ] || tex3ds -f rgba8 -o $$o $(TWODS)/assets/$$t; done
	@if [ -d data ]; then cp -ru data/. romfs/; fi

$(BUILD):
	@mkdir -p $@

clean:
	@echo clean $(TARGET) ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf romfs

else

$(OUTPUT).3dsx : $(OUTPUT).elf $(OUTPUT).smdh $(wildcard $(TOPDIR)/romfs/*)
$(OUTPUT).elf : $(OFILES) $(TWODS)/lib/libtwods.a $(OPENGL3DS)/lib/libopengl3ds_noglsl.a

-include $(DEPSDIR)/*.d

endif
