# Host unit tests for the pure parts of TwoDS (everything but src/gl, src/app and the 3DS
# platform bits): maths, scene graph, textures / uvs, batching decisions (recording device),
# geometry, text layout, events, ticker, assets parsing, filters (TEV simulator).
#   make -C tests run            (HOSTCXX=<host g++/clang++>; default: g++ from PATH, or
#                                 MSYS2 ucrt64 g++ at /e/App/msys64 when present)
UCRT := /e/App/msys64/ucrt64/bin
ifneq ($(wildcard $(UCRT)/g++.exe),)
HOSTCXX ?= $(UCRT)/g++.exe
export PATH := $(UCRT):$(PATH)
else
HOSTCXX ?= g++
endif

LIBSRC := $(foreach d,core scene text filters events assets platform,$(wildcard ../src/$(d)/*.cpp))
OUT    := out/twods_tests.exe
OBJS   := $(patsubst ../src/%.cpp,out/lib/%.o,$(LIBSRC)) $(patsubst %.cpp,out/%.o,$(wildcard *.cpp))
FLAGS  := -std=gnu++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -I../include -I../src -I.

all: $(OUT)

out/lib/%.o: ../src/%.cpp $(wildcard ../include/two/*.h) $(wildcard ../src/*/*.h)
	@mkdir -p $(dir $@)
	$(HOSTCXX) $(FLAGS) -c -o $@ $<

out/%.o: %.cpp $(wildcard *.h) $(wildcard ../include/two/*.h)
	@mkdir -p $(dir $@)
	$(HOSTCXX) $(FLAGS) -c -o $@ $<

$(OUT): $(OBJS)
	$(HOSTCXX) -static -o $@ $(OBJS)

run: $(OUT)
	./$(OUT)

clean:
	rm -rf out

# host micro-benchmark of the retained path (-O2 like the library)
BENCH := out/bench.exe
$(BENCH): bench/bench.cpp $(LIBSRC) $(wildcard ../include/two/*.h)
	@mkdir -p out
	$(HOSTCXX) -std=gnu++17 -O2 -I../include -I../src -I. -static -o $@ bench/bench.cpp $(LIBSRC)

bench: $(BENCH)
	./$(BENCH)
