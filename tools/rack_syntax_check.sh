#!/usr/bin/env bash
# Syntax-checks the plugin sources against VCV Rack 2 headers, for machines without the Rack SDK
# (cloud agent sessions cannot download it). Run: make check-rack
#
# First run clones Rack's headers and the few header-only deps they need (about 1 minute; needs github.com) into
# build/rack-headers/. GL and speexdsp are stubbed, so this checks compilation against the Rack API only:
# it does not link, and it is not a substitute for the real build in CI.
set -euo pipefail
cd "$(dirname "$0")/.."

RACK_REF=${RACK_REF:-v2.6.6}
JANSSON_REF=${JANSSON_REF:-v2.14}
CACHE=build/rack-headers/$RACK_REF
R=$CACHE/Rack
STUB=$CACHE/stub

if [ ! -f "$CACHE/.ready" ]; then
	echo "check-rack: fetching Rack $RACK_REF headers into $CACHE (first run only)"
	rm -rf "$CACHE"
	mkdir -p "$CACHE" "$STUB/GL" "$STUB/speex"
	git -c advice.detachedHead=false clone -q --depth 1 -b "$RACK_REF" https://github.com/VCVRack/Rack "$R"
	git -C "$R" submodule update -q --init --depth 1 \
		dep/nanovg dep/nanosvg dep/glfw dep/filesystem dep/pffft dep/simde dep/oui-blendish dep/fuzzysearchdatabase
	git -c advice.detachedHead=false clone -q --depth 1 -b "$JANSSON_REF" https://github.com/akheron/jansson "$CACHE/jansson"
	cp "$CACHE/jansson/src/jansson.h" "$STUB/"
	sed -e 's/@json_inline@/inline/' -e 's/@json_int_t@/long long/' -e 's/@json_have_long_long@/1/' \
		-e 's/@json_have_localeconv@/1/' -e 's/@json_have_atomic_builtins@/1/' -e 's/@json_have_sync_builtins@/1/' \
		-e 's/@[a-z_]*@/0/' "$CACHE/jansson/src/jansson_config.h.in" > "$STUB/jansson_config.h"
	cat > "$STUB/GL/glew.h" <<-'EOF'
	#pragma once
	typedef unsigned int GLuint; typedef int GLint; typedef unsigned int GLenum; typedef float GLfloat;
	EOF
	printf '#pragma once\n#include <GL/glew.h>\n' > "$STUB/GL/gl.h"
	cat > "$STUB/speex/speex_resampler.h" <<-'EOF'
	#pragma once
	typedef struct SpeexResamplerState_ SpeexResamplerState;
	typedef unsigned spx_uint32_t;
	#define SPEEX_RESAMPLER_QUALITY_DEFAULT 4
	extern "C" {
	void speex_resampler_destroy(SpeexResamplerState*);
	SpeexResamplerState* speex_resampler_init(spx_uint32_t, spx_uint32_t, spx_uint32_t, int, int*);
	void speex_resampler_set_input_stride(SpeexResamplerState*, spx_uint32_t);
	void speex_resampler_set_output_stride(SpeexResamplerState*, spx_uint32_t);
	int speex_resampler_process_float(SpeexResamplerState*, spx_uint32_t, const float*, spx_uint32_t*, float*, spx_uint32_t*);
	}
	EOF
	touch "$CACHE/.ready"
fi

CXX=${CXX:-c++}
# Same language level and warnings as Rack's compile.mk; src/ first, because Rack also has a plugin.hpp.
flags=(-std=c++11 -fsyntax-only -Wall -Wextra -Wno-unused-parameter -Werror -DARCH_LIN -Isrc
	-I"$R/include" -I"$R/dep/include" -I"$R/dep/nanovg/src" -I"$R/dep/nanosvg/src" -I"$R/dep/oui-blendish"
	-I"$R/dep/pffft" -I"$R/dep/glfw/include" -I"$R/dep/filesystem/include" -I"$R/dep/fuzzysearchdatabase/src"
	-I"$R/dep/simde" -I"$STUB")
n=0 bad=0
for f in src/*.cpp src/*/*.cpp; do
	n=$((n + 1))
	if ! out=$("$CXX" "${flags[@]}" "$f" 2>&1); then
		bad=$((bad + 1))
		echo "FAIL $f"
		printf '%s\n' "$out" | grep -E 'error' | head -10
	fi
done
echo "check-rack: $n files against Rack $RACK_REF headers (C++11), $bad failures"
[ "$bad" -eq 0 ]
