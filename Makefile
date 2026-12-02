# Dormant Audio: one VCV Rack plugin, many modules.
# Each module <Slug> keeps its files in src/<Slug>/, res/<Slug>/, docs/<Slug>/, test/<Slug>/ and tools/<Slug>/.
RACK_DIR ?= $(HOME)/Rack-SDK

FLAGS += -Isrc
# One language mode for the plugin and the tests (C++ review M3).
CXXSTD := -std=c++17

# Engine tests are built twice. First with sanitizers that stop at the first error, and engine asserts
# (float-cast-overflow is not in GCC's `undefined`). Then with Rack's release flags from compile.mk, because that is
# what ships; -march=nehalem is Rack's x64 baseline.
TEST_FLAGS := $(CXXSTD) -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -DENGINE_ASSERTS
RELEASE_TEST_FLAGS := $(CXXSTD) -O3 -funsafe-math-optimizations -Wall -Wextra -Werror
ifeq ($(shell uname -m),x86_64)
RELEASE_TEST_FLAGS += -march=nehalem
endif
SOURCES += $(wildcard src/*.cpp src/*/*.cpp)
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

# Tests and art don't need the SDK, so only the plugin build requires it.
NO_SDK_GOALS := check check-% test test-% art art-%
ifneq ($(wildcard $(RACK_DIR)/plugin.mk),)
include $(RACK_DIR)/plugin.mk
# After plugin.mk, so it overrides compile.mk's -std=c++11: the plugin and the tests use the same language mode.
# macOS x64 builds with -mmacosx-version-min=10.9, so C++17 language features are fine, but library features that
# need a newer libc++ runtime (std::optional::value, std::visit, std::filesystem, aligned new) can break the Mac build.
CXXFLAGS += $(CXXSTD)
else ifneq ($(filter-out $(NO_SDK_GOALS),$(or $(MAKECMDGOALS),all)),)
$(error Rack SDK not found at $(RACK_DIR). Set RACK_DIR, or run only: make check / make test / make art)
endif

# ---- check: everything an agent or CI runs before calling a change done (see AGENTS.md) ----
check: test check-manifest

check-manifest:
	@python3 tools/check_manifest.py

# Plugin sources against Rack 2 headers (C++17, as the plugin builds), for machines without the SDK. Not part of `check`: needs github.com.
check-rack:
	@bash tools/rack_syntax_check.sh

# ---- tests (plain clang++, no Rack): `make test` runs every module's tests ----
test: test-Moire

# ---- art (regenerates res/<Slug>/*.svg; run through uv): `make art` rebuilds every module's art ----
art: art-Moire

.PHONY: check check-manifest check-rack test art

# ---- Moire ----
test-Moire: build/Moire/engine_test build/Moire/engine_test_release
	./build/Moire/engine_test test/Moire/golden.txt
	./build/Moire/engine_test_release test/Moire/golden.txt

build/Moire/engine_test: test/Moire/engine_test.cpp src/Moire/engine.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(TEST_FLAGS) -Isrc/Moire $< -o $@

build/Moire/engine_test_release: test/Moire/engine_test.cpp src/Moire/engine.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(RELEASE_TEST_FLAGS) -Isrc/Moire $< -o $@

art-Moire:
	uv run -q --no-project --with fonttools python tools/Moire/panel.py

.PHONY: test-Moire art-Moire
