#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

static void applyFPS() {
	auto mod = Mod::get();
	double fps = 60.0;
	if (mod->getSettingValue<bool>("enabled")) {
		fps = static_cast<double>(mod->getSettingValue<int64_t>("fps"));
		if (fps < 30.0) fps = 30.0;
	}
	CCDirector::get()->setAnimationInterval(1.0 / fps);
}

$on_mod(Loaded) {
	listenForSettingChanges("enabled", [](bool) { applyFPS(); });
	listenForSettingChanges("fps", [](int64_t) { applyFPS(); });
}

class $modify(MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) return false;
		applyFPS();
		return true;
	}
};

class $modify(PlayLayer) {
	bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
		if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
		applyFPS();
		return true;
	}
};
