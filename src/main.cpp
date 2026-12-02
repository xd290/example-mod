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

class $modify(FpsMenu, MenuLayer) {
	struct Fields {
		CCLabelBMFont* label = nullptr;
		float acc = 0.f;
		int frames = 0;
	};

	bool init() {
		if (!MenuLayer::init()) return false;
		applyFPS();

		auto label = CCLabelBMFont::create("FPS: ...", "bigFont.fnt");
		label->setScale(0.5f);
		label->setAnchorPoint({0.f, 1.f});
		label->setPosition({5.f, CCDirector::get()->getWinSize().height - 5.f});
		this->addChild(label);
		m_fields->label = label;

		this->schedule(schedule_selector(FpsMenu::tick));
		return true;
	}

	void tick(float dt) {
		m_fields->acc += dt;
		m_fields->frames++;
		if (m_fields->acc >= 1.f) {
			auto txt = fmt::format("FPS: {:.0f}", m_fields->frames / m_fields->acc);
			m_fields->label->setString(txt.c_str());
			m_fields->acc = 0.f;
			m_fields->frames = 0;
		}
	}
};

class $modify(PlayLayer) {
	bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
		if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
		applyFPS();
		return true;
	}
};
