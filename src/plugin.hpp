#pragma once
#include <rack.hpp>

using namespace rack;

extern Plugin* pluginInstance;

// One line per module, defined in src/<Slug>/<Slug>.cpp. Also add it to init() in plugin.cpp and to plugin.json.
extern Model* modelMoire;
