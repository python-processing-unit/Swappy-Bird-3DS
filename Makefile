#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET   : name of the output
# BUILD    : directory for object files and generated headers
# SOURCES  : directories containing C/C++ sources
# INCLUDES : directories containing headers
# ROMFS    : directory embedded into the .3dsx
# ICON     : 48x48 SMDH icon
#---------------------------------------------------------------------------------
TARGET      := Swappy-Bird
BUILD       := build
SOURCES     := source
INCLUDES    := include
DATA        :=
ROMFS       := romfs
ICON        := icon.png

APP_TITLE       := Swappy Bird
APP_DESCRIPTION := Swappy Bird for the Nintendo 3DS
APP_AUTHOR      := Swappy Bird contributors

#---------------------------------------------------------------------------------
# code generation options
#---------------------------------------------------------------------------------
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS  := -g -Wall -Wextra -O2 -mword-relocations \
           -ffunction-sections -fdata-sections \
           $(ARCH)
CFLAGS  += $(INCLUDE) -D__3DS__

ASFLAGS := -g $(ARCH)
LDFLAGS = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS    := -lcitro2d -lcitro3d -lctru -lm
LIBDIRS := $(CTRULIB)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)

export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
                  $(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES := $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export LD := $(CC)

#---------------------------------------------------------------------------------
# Sprite atlas: assets/sprites/*.png -> romfs/gfx/sprites.t3x
# tex3ds also writes build/sprites.h, which maps every file name to its index.
#---------------------------------------------------------------------------------
export SPRITE_PNGS := $(sort $(wildcard $(CURDIR)/gfx/*.png))
export SPRITE_T3X  := $(CURDIR)/$(ROMFS)/gfx/sprites.t3x
export SPRITE_HDR  := $(CURDIR)/$(BUILD)/sprites.h

export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES_BIN     := $(addsuffix .o,$(BINFILES))
export OFILES         := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES))) $(SPRITE_HDR)

export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)

export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export _3DSXDEPS := $(if $(NO_SMDH),,$(OUTPUT).smdh)

ifneq ($(strip $(ICON)),)
export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(strip $(ROMFS)),)
export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif

.PHONY: all clean

#---------------------------------------------------------------------------------
all: $(BUILD) $(SPRITE_T3X) $(SPRITE_HDR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

#---------------------------------------------------------------------------------
# tex3ds generates both files in one pass.  The grouped target (&:) keeps make
# from running the command twice when both are out of date.
#---------------------------------------------------------------------------------
$(SPRITE_T3X) $(SPRITE_HDR) &: $(SPRITE_PNGS)
	@echo sprites.t3x
	@mkdir -p $(dir $(SPRITE_T3X)) $(dir $(SPRITE_HDR))
	@tex3ds --atlas --border transparent --format rgba8 \
	        --header $(SPRITE_HDR) --output $(SPRITE_T3X) $(SPRITE_PNGS)

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(CURDIR)/$(ROMFS)/gfx

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx : $(OUTPUT).elf $(_3DSXDEPS) $(SPRITE_T3X)

$(OFILES_SOURCES) : $(HFILES)

$(OUTPUT).elf : $(OFILES)

#---------------------------------------------------------------------------------
-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
