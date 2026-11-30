# Dormant Audio: one VCV Rack plugin, many modules.
# Each module <Slug> keeps its files in src/<Slug>/, res/<Slug>/, docs/<Slug>/, test/<Slug>/ and tools/<Slug>/.
RACK_DIR ?= $(HOME)/Rack-SDK

FLAGS += -Isrc
SOURCES += $(wildcard src/*.cpp src/*/*.cpp)
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

# Tests and art don't need the SDK, so only the plugin build requires it.
NO_SDK_GOALS := test test-% art art-%
ifneq ($(wildcard $(RACK_DIR)/plugin.mk),)
include $(RACK_DIR)/plugin.mk
else ifneq ($(filter-out $(NO_SDK_GOALS),$(or $(MAKECMDGOALS),all)),)
$(error Rack SDK not found at $(RACK_DIR). Set RACK_DIR, or run only: make test / make art)
endif

# ---- tests (plain clang++, no Rack): `make test` runs every module's tests ----
test: test-Moire

# ---- art (regenerates res/<Slug>/*.svg; run through uv): `make art` rebuilds every module's art ----
art: art-Moire

.PHONY: test art

# ---- Moire ----
test-Moire: build/Moire/engine_test
	./build/Moire/engine_test test/Moire/golden.txt

build/Moire/engine_test: test/Moire/engine_test.cpp src/Moire/engine.hpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc/Moire $< -o $@

art-Moire:
	uv run -q --no-project --with fonttools python tools/Moire/panel.py

.PHONY: test-Moire art-Moire
