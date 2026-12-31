# Makefile | /Makefile | rev 1.0.0
CXX ?= g++
AR ?= ar
CXXFLAGS ?= -O3 -std=c++11 -Wall -Wextra -Wpedantic
OUT := build
SRC := .
OBJECTS := $(addprefix $(OUT)/,boxfilter.o guided.o grid.o image.o lattice.o propagated.o)
LIB := $(OUT)/libimagefilter.a
IMAGES := build/images/astronaut.ppm build/images/coffee.ppm

.PHONY: all clean test benchmark images compare sanitize reference
all: $(LIB)

$(OUT):
	mkdir -p "$@"

$(OUT)/boxfilter.o: $(SRC)/boxfilter/boxfilter.cpp
$(OUT)/guided.o: $(SRC)/fast\ guided\ filter/fast_guided_filter.cpp
$(OUT)/grid.o: $(SRC)/fast\ bilateral\ filter/fast_bilateral_filter.cpp
$(OUT)/image.o: $(SRC)/permutohedral\ bilateral\ filter/Image.cpp
$(OUT)/lattice.o: $(SRC)/permutohedral\ bilateral\ filter/permutohedral_bilateral_filter.cpp
$(OUT)/propagated.o: $(SRC)/propagated\ filter/propagated\ filter.cpp
$(OUT)/test.o: testing/test.cpp
$(OUT)/benchmark.o: testing/benchmark.cpp
$(OBJECTS) $(OUT)/test.o $(OUT)/benchmark.o: | $(OUT)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c "$<" -o "$@"

$(OBJECTS) $(OUT)/test.o $(OUT)/benchmark.o: Makefile

$(LIB): $(OBJECTS)
	$(AR) rcs $@ $^

$(OUT)/test: $(OUT)/test.o $(LIB)
$(OUT)/benchmark: $(OUT)/benchmark.o $(LIB)
$(OUT)/test $(OUT)/benchmark:
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

test: $(OUT)/test
	./$(OUT)/test

sanitize:
	$(MAKE) OUT=build/sanitize CXXFLAGS="$(CXXFLAGS) -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer" test

images:
	bash testing/images.sh

benchmark: $(OUT)/benchmark images
	./$(OUT)/benchmark $(IMAGES)

# Keep legacy objects and symbols in a separate executable. The reference
# requires Git history and an x86 SSE2 toolchain. Normal builds need neither.
build/reference/.ready: testing/reference.sh testing/lattice.patch | build
	bash testing/reference.sh
	touch $@

reference: build/reference/.ready
	$(MAKE) OUT=build/reference/obj SRC=build/reference build/reference/obj/benchmark

compare: $(OUT)/benchmark reference images
	python3 testing/compare.py build/reference/obj/benchmark $(OUT)/benchmark $(IMAGES)

clean:
	rm -rf build

-include $(OBJECTS:.o=.d) $(OUT)/test.d $(OUT)/benchmark.d
