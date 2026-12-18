# airCase: native air/OS (Haiku) build.
#   make              builds build-haiku/airCase
#   make check        runs the core tests (here, on air/OS)
#   make check-host   runs the core tests on Linux (with ASan/UBSan)
#   make package      builds artifacts/aircase-<version>-<arch>.hpkg on air/OS
# tools/build-cross.sh runs this Makefile with an air/OS cross SDK from Linux.
.DEFAULT_GOAL := all
CXX ?= g++
BUILD ?= build-haiku
# BAboutWindow lives in the private shared headers (haiku_devel ships them);
# '=' is relative to the (cross) sysroot.
PRIVATE_HEADERS ?= =/boot/system/develop/headers/private
CPPFLAGS += -Isrc -Ivendor $(APP_CPPFLAGS)
HAIKU_CPPFLAGS = -I$(PRIVATE_HEADERS)/shared -I$(PRIVATE_HEADERS)/interface
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-multichar -Wno-unused-parameter \
	-Wno-missing-field-initializers -Wno-sign-compare
RC ?= rc
XRES ?= xres
MIMESET ?= mimeset

# core: model, library, barcode reading, picture analysis, the catalog
# lookups (portable, tested on Linux). net: libcurl transport. capture: the
# camera (Media Kit). ui: the Be API application.
CORE_SRC = $(wildcard src/core/*.cpp)
NET_SRC = $(wildcard src/net/*.cpp)
APP_SRC = $(wildcard src/ui/*.cpp) $(wildcard src/capture/*.cpp)
CORE_OBJ = $(CORE_SRC:%.cpp=$(BUILD)/%.o)
NET_OBJ = $(NET_SRC:%.cpp=$(BUILD)/%.o)
APP_OBJ = $(APP_SRC:%.cpp=$(BUILD)/%.o)
TEST_SRC = $(wildcard tests/*.cpp)
TEST_OBJ = $(TEST_SRC:%.cpp=$(BUILD)/%.o)

CORE_LIBS = -lpthread
LIBS = -lbe -ltracker -ltranslation -lmedia -llocalestub -lcurl -lnetwork

.PHONY: all package check check-host lookup-host clean

all: $(BUILD)/airCase

$(BUILD)/airCase.rsrc: resources/airCase.rdef $(wildcard resources/*.hvif)
	mkdir -p $(BUILD)
	$(RC) -I resources -o $@ resources/airCase.rdef

$(BUILD)/airCase: $(APP_OBJ) $(CORE_OBJ) $(NET_OBJ) $(BUILD)/airCase.rsrc
	$(CXX) $(APP_LDFLAGS) -o $@.new $(APP_OBJ) $(CORE_OBJ) $(NET_OBJ) $(LIBS)
	$(XRES) -o $@.new $(BUILD)/airCase.rsrc
	$(MIMESET) -f $@.new
	mv $@.new $@

$(BUILD)/src/ui/%.o: src/ui/%.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(HAIKU_CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/aircase_tests: $(TEST_OBJ) $(CORE_OBJ)
	$(CXX) -o $@ $(TEST_OBJ) $(CORE_OBJ) $(CORE_LIBS)

check: $(BUILD)/aircase_tests
	$(BUILD)/aircase_tests $(FILTER)

check-host:
	$(MAKE) BUILD=build-host CXX=g++ CXXFLAGS="-O1 -g -fsanitize=address,undefined" \
		CORE_LIBS="$(CORE_LIBS) -fsanitize=address,undefined" check

# The lookup tool against real services or tools/fake-catalog.py:
#   make lookup-host && build-host/aircase_lookup 9780141036144
# Linux hosts without libcurl's headers can use the air/OS SDK's
# (CURL_INCLUDE) with the host's libcurl.so.4 (CURL_LIB).
CURL_INCLUDE ?=
CURL_LIB ?= -lcurl
$(BUILD)/aircase_lookup: $(BUILD)/tools/lookup.o $(CORE_OBJ) $(BUILD)/src/net/CurlHttp.o
	$(CXX) -o $@ $^ $(CORE_LIBS) $(CURL_LIB)

lookup-host:
	$(MAKE) BUILD=build-host CXX=g++ CXXFLAGS="-O1 -g -fsanitize=address,undefined" \
		APP_CPPFLAGS="$(CURL_INCLUDE)" \
		CORE_LIBS="$(CORE_LIBS) -fsanitize=address,undefined" build-host/aircase_lookup

package: all
	@echo "on Linux: tools/build-cross.sh x86_64 && tools/package.sh x86_64"

clean:
	rm -rf build-haiku build-host build-x86_64 build-arm64

-include $(CORE_OBJ:.o=.d) $(NET_OBJ:.o=.d) $(APP_OBJ:.o=.d) $(TEST_OBJ:.o=.d)
