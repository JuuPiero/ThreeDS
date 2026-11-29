#---------------------------------------------------------------------------------
# ThreeDS - a three.js-like 3D library for Nintendo 3DS homebrew, on top of Opengl3DS.
#
#   make            build lib/libthreeds.a
#   make examples   build every examples/*/ as a .3dsx (needs Opengl3DS built: make -C $(OPENGL3DS))
#   make tests      build and run the host unit tests (host g++, see tests/Makefile)
#   make clean
#
# OPENGL3DS = path of the Opengl3DS checkout (include/ + lib/libopengl3ds.a).
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/3ds_rules

OPENGL3DS ?= $(abspath $(CURDIR)/../Opengl3DS)

TARGET   := threeds
BUILD    := build
SOURCES  := src/math src/core src/objects src/cameras src/lights src/materials src/geometries src/textures \
            src/loaders src/animation src/renderers src/scenes src/extras src/renderers/shaders src/postprocessing
INCLUDES := include

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS   := -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -O2 -mword-relocations \
            -ffunction-sections -fdata-sections -ffast-math $(ARCH)
CFLAGS   += $(INCLUDE) -D__3DS__
CXXFLAGS := $(CFLAGS) -std=gnu++17 -fno-rtti -fno-exceptions
ASFLAGS  := -g $(ARCH)

LIBDIRS  := $(CTRULIB)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT  := $(CURDIR)/lib/lib$(TARGET).a
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CPPFILES     := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
PICAFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
export OFILES_BIN := $(PICAFILES:.v.pica=.shbin.o)
export HFILES := $(PICAFILES:.v.pica=_shbin.h)
export OFILES := $(OFILES_BIN) $(CPPFILES:.cpp=.o)

export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  -I$(OPENGL3DS)/include \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)

.PHONY: $(BUILD) clean all examples tests

all: $(BUILD)

lib:
	@[ -d $@ ] || mkdir -p $@

$(BUILD): lib
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C tools/threeds-glsl
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

examples: all
	@for d in examples/*/; do if [ -f $$d/Makefile ]; then $(MAKE) --no-print-directory -C $$d OPENGL3DS=$(OPENGL3DS) || exit 1; fi; done

tests:
	@$(MAKE) --no-print-directory -C tests run

clean:
	@echo clean ...
	@rm -fr $(BUILD) lib
	@for d in examples/*/; do if [ -f $$d/Makefile ]; then $(MAKE) --no-print-directory -C $$d clean; fi; done
	@$(MAKE) --no-print-directory -C tests clean

else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT) : $(OFILES)

$(filter-out $(OFILES_BIN),$(OFILES)) : $(HFILES)

.PRECIOUS : %.shbin
%.shbin.o %_shbin.h : %.shbin
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
