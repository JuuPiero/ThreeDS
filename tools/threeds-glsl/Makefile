# Host build of tools/bin/threeds-glsl[.exe]: expands ShaderMaterial / RawShaderMaterial GLSL the
# way the renderer does (three.js prefixes + #include chunks, src/materials/ShaderLib.cpp) so the
# examples' build can bake the exact texts with Opengl3DS's glsl2pica.
UCRT := /e/App/msys64/ucrt64/bin
ifneq ($(wildcard $(UCRT)/g++.exe),)
HOSTCXX ?= $(UCRT)/g++.exe
export PATH := $(UCRT):$(PATH)
EXE := .exe
else
HOSTCXX ?= g++
EXE :=
endif
SRC := main.cpp ../../src/materials/ShaderLib.cpp
OUT := ../bin/threeds-glsl$(EXE)

all: $(OUT)

$(OUT): $(SRC) ../../include/three/materials/ShaderLib.h
	@mkdir -p ../bin
	$(HOSTCXX) -std=c++17 -O2 -Wall -static -I../../include -o $@ $(SRC)

clean:
	rm -f $(OUT)
