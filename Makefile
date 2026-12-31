# Makefile | /Makefile | rev 1.0.0
CXX ?= g++
AR ?= ar
CXXFLAGS ?= -O3 -std=c++11 -Wall -Wextra -Wpedantic
OUT := build
SRC := .
OBJECTS := $(addprefix $(OUT)/,boxfilter.o guided.o grid.o image.o lattice.o propagated.o)
ORACLES := $(OUT)/reference_cas.o $(OUT)/reference_domain.o
ifeq ($(SRC),.)
OBJECTS += $(OUT)/contrast_adaptive.o $(OUT)/domain_transform.o
else
$(OUT)/benchmark.o: override CPPFLAGS += -DIMAGE_FILTER_REFERENCE
BENCH_EXTRA := $(ORACLES)
endif
LIB := $(OUT)/libimagefilter.a
IMAGES := build/images/astronaut.ppm build/images/coffee.ppm

.PHONY: all clean test benchmark images compare sanitize reference quality
all: $(LIB)

$(OUT):
	mkdir -p "$@"

$(OUT)/boxfilter.o: $(SRC)/boxfilter/boxfilter.cpp
$(OUT)/guided.o: $(SRC)/fast\ guided\ filter/fast_guided_filter.cpp
$(OUT)/grid.o: $(SRC)/fast\ bilateral\ filter/fast_bilateral_filter.cpp
$(OUT)/image.o: $(SRC)/permutohedral\ bilateral\ filter/Image.cpp
$(OUT)/lattice.o: $(SRC)/permutohedral\ bilateral\ filter/permutohedral_bilateral_filter.cpp
$(OUT)/propagated.o: $(SRC)/propagated\ filter/propagated\ filter.cpp
$(OUT)/contrast_adaptive.o: sharpen/contrast_adaptive.cpp
$(OUT)/domain_transform.o: sharpen/domain_transform.cpp
$(OUT)/reference_cas.o: testing/reference_cas.cpp
$(OUT)/reference_domain.o: testing/reference_domain.cpp
$(OUT)/test_sharpen.o: testing/test_sharpen.cpp
$(OUT)/test.o: testing/test.cpp
$(OUT)/benchmark.o: testing/benchmark.cpp
COMPILE := $(OBJECTS) $(ORACLES) $(OUT)/test.o $(OUT)/test_sharpen.o $(OUT)/benchmark.o
$(COMPILE): | $(OUT)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c "$<" -o "$@"

$(COMPILE): Makefile

$(LIB): $(OBJECTS)
	$(AR) rcs $@ $^

$(OUT)/test: $(OUT)/test.o $(OUT)/test_sharpen.o $(ORACLES) $(LIB)
$(OUT)/benchmark: $(OUT)/benchmark.o $(BENCH_EXTRA) $(LIB)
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

quality: $(OUT)/benchmark images
	./$(OUT)/benchmark --quality $(IMAGES)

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

-include $(COMPILE:.o=.d)
