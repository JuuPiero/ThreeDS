# Host unit tests for the pure parts of ThreeDS (everything but src/renderers): math, geometry
# generators, scene graph, animation, raycaster, JSON / glTF parsing, image helpers.
#   make -C tests run            (HOSTCXX=<host g++/clang++>; default: g++ from PATH, or
#                                 MSYS2 ucrt64 g++ at /e/App/msys64 when present)
UCRT := /e/App/msys64/ucrt64/bin
ifneq ($(wildcard $(UCRT)/g++.exe),)
HOSTCXX ?= $(UCRT)/g++.exe
export PATH := $(UCRT):$(PATH)
else
HOSTCXX ?= g++
endif

LIBSRC := $(foreach d,math core objects cameras lights materials geometries textures loaders animation scenes extras,$(wildcard ../src/$(d)/*.cpp))
SRC    := $(LIBSRC) $(wildcard *.cpp)
OUT    := out/threeds_tests.exe
OBJS   := $(patsubst ../src/%.cpp,out/lib/%.o,$(LIBSRC)) $(patsubst %.cpp,out/%.o,$(wildcard *.cpp))
FLAGS  := -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -I../include -I.

all: $(OUT)

out/lib/%.o: ../src/%.cpp $(wildcard ../include/three/*/*.h) $(wildcard ../include/three/*.h)
	@mkdir -p $(dir $@)
	$(HOSTCXX) $(FLAGS) -c -o $@ $<

out/%.o: %.cpp $(wildcard *.h) $(wildcard ../include/three/*/*.h)
	@mkdir -p $(dir $@)
	$(HOSTCXX) $(FLAGS) -c -o $@ $<

$(OUT): $(OBJS)
	$(HOSTCXX) -static -o $@ $(OBJS)

run: $(OUT)
	./$(OUT)

clean:
	rm -rf out
