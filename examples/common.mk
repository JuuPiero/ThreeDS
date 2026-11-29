#---------------------------------------------------------------------------------
# Shared Makefile for the ThreeDS examples. An example's Makefile only does:
#     include ../common.mk
# Sources: source/*.cpp, *.v.pica (picasso shaders, embedded as <name>_shbin.h);
# romfs/ (optional) is packed into the .3dsx.
# GLSL for ShaderMaterial: source/shaders/<name>.vert + <name>.frag are baked at build time by
# Opengl3DS's glsl2pica --bake into baked_shaders.c / .h (sources as <name>_vert / <name>_frag
# strings, program containers registered by hash): ShaderMaterial loads them without compiling.
# OPENGL3DS = Opengl3DS checkout (default ../../../Opengl3DS next to ThreeDS).
#---------------------------------------------------------------------------------
.SUFFIXES:

THREEDS   := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
OPENGL3DS ?= $(abspath $(THREEDS)/../Opengl3DS)

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET   := $(notdir $(CURDIR))
BUILD    := build
SOURCES  := source
INCLUDES := include
ROMFS    := $(if $(wildcard $(CURDIR)/romfs),romfs,)
APP_TITLE       ?= ThreeDS $(TARGET)
APP_DESCRIPTION ?= three.js-like 3D for the 3DS
APP_AUTHOR      ?= ThreeDS

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS   := -g -Wall -O2 -mword-relocations -ffunction-sections -ffast-math $(ARCH)
CFLAGS   += $(INCLUDE) -D__3DS__
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)

LIBS     := -lthreeds -lopengl3ds -lcitro3d -lctru -lm

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CPPFILES  := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
PICAFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHADERVERT := $(wildcard $(CURDIR)/source/shaders/*.vert)
export BAKEINPUTS := $(foreach v,$(SHADERVERT),$(v) $(v:.vert=.frag))
export GLSL2PICA := $(OPENGL3DS)/tools/bin/glsl2pica$(if $(wildcard $(OPENGL3DS)/tools/bin/glsl2pica.exe),.exe,)

export LD := $(CXX)
export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(if $(SHADERVERT),baked_shaders.o,)
export OFILES_BIN     := $(PICAFILES:.v.pica=.shbin.o)
export OFILES         := $(OFILES_BIN) $(OFILES_SOURCES)
export HFILES         := $(PICAFILES:.v.pica=_shbin.h) $(if $(SHADERVERT),baked_shaders.h,)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) -I$(THREEDS)/include \
                   -I$(OPENGL3DS)/include $(foreach dir,$(CTRULIB),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := -L$(THREEDS)/lib -L$(OPENGL3DS)/lib $(foreach dir,$(CTRULIB),-L$(dir)/lib)
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
ifneq ($(ROMFS),)
export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif
export APP_ICON := $(DEVKITPRO)/libctru/default_icon.png

.PHONY: all clean $(BUILD)

all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

clean:
	@echo clean $(TARGET) ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf

else

$(OUTPUT).3dsx : $(OUTPUT).elf $(OUTPUT).smdh
$(OFILES_SOURCES) : $(HFILES)
$(OUTPUT).elf : $(OFILES) $(THREEDS)/lib/libthreeds.a $(OPENGL3DS)/lib/libopengl3ds.a

.PRECIOUS : %.shbin
%.shbin.o %_shbin.h : %.shbin
	@echo $(notdir $<)
	@$(bin2o)

baked_shaders.c baked_shaders.h : $(BAKEINPUTS)
	@echo baking GLSL: $(notdir $(BAKEINPUTS))
	@$(GLSL2PICA) --bake baked_shaders.c $(BAKEINPUTS)

-include $(DEPSDIR)/*.d

endif
