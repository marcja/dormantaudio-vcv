#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	// Modules, in the order of plugin.json's "modules"
	p->addModel(modelMoire);
}
