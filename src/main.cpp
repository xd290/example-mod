#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

static float getHoldRatio() {
    auto dir = Mod::get()->getSettingValue<std::string>("direction");
    float tilt = static_cast<float>(Mod::get()->getSettingValue<int64_t>("tilt-strength")) / 100.0f;

    if (dir == "Up") return 0.50f + tilt;
    if (dir == "Down") return 0.50f - tilt;
    return 0.50f;
}

class $modify(SpamGameLayer, GJBaseGameLayer) {
    struct Fields {
        float m_timer = 0.0f;
        bool m_isPressed = false;
    };

    void update(float dt) {
        GJBaseGameLayer::update(dt);

        auto playLayer = PlayLayer::get();
        if (!playLayer || !m_player1) return;

        bool spamEnabled = Mod::get()->getSettingValue<bool>("enable-spam");
        
        if (!spamEnabled) {
            if (m_fields->m_isPressed) {
                this->handleButton(false, 1, true);
                m_fields->m_isPressed = false;
            }
            m_fields->m_timer = 0.0f;
            return;
        }

        int64_t cps = Mod::get()->getSettingValue<int64_t>("cps");
        if (cps < 1) cps = 1;

        float totalCycle = 1.0f / static_cast<float>(cps);
        float holdRatio = getHoldRatio();
        
        float pressDuration = totalCycle * holdRatio;
        float releaseDuration = totalCycle * (1.0f - holdRatio);

        m_fields->m_timer += dt;

        if (!m_fields->m_isPressed) {
            if (m_fields->m_timer >= releaseDuration) {
                m_fields->m_timer = 0.0f;
                m_fields->m_isPressed = true;
                this->handleButton(true, 1, true);
            }
        } else {
            if (m_fields->m_timer >= pressDuration) {
                m_fields->m_timer = 0.0f;
                m_fields->m_isPressed = false;
                this->handleButton(false, 1, true);
            }
        }
    }
};

class $modify(SpamPlayLayer, PlayLayer) {
    struct Fields {
        CCMenuItemSpriteExtra* m_spamBtn = nullptr;
        CCMenuItemSpriteExtra* m_dirBtn = nullptr;
    };

    CircleButtonSprite* makeDirSprite(std::string const& dir) {
        const char* frame = "GJ_arrow_03_001.png";
        CircleBaseColor color = CircleBaseColor::Blue;
        float rotation = 180.f;

        if (dir == "Up") {
            color = CircleBaseColor::Cyan;
            rotation = 90.f;
        } else if (dir == "Down") {
            color = CircleBaseColor::Pink;
            rotation = -90.f;
        }

        auto sprite = CircleButtonSprite::createWithSpriteFrameName(
            frame,
            0.75f,
            color,
            CircleBaseSize::Small
        );
        if (auto inner = sprite->getTopNode()) {
            inner->setRotation(rotation);
        }
        sprite->setScale(0.65f);
        return sprite;
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        if (Mod::get()->getSettingValue<bool>("show-button")) {
            auto winSize = CCDirector::sharedDirector()->getWinSize();

            bool active = Mod::get()->getSettingValue<bool>("enable-spam");
            auto toggleSprite = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_playBtn2_001.png",
                0.75f,
                active ? CircleBaseColor::Green : CircleBaseColor::Gray,
                CircleBaseSize::Small
            );
            toggleSprite->setScale(0.65f);

            auto toggleBtn = CCMenuItemSpriteExtra::create(
                toggleSprite,
                this,
                menu_selector(SpamPlayLayer::onToggleSpam)
            );
            toggleBtn->setPosition({0.f, 0.f});

            auto dir = Mod::get()->getSettingValue<std::string>("direction");
            auto dirBtn = CCMenuItemSpriteExtra::create(
                this->makeDirSprite(dir),
                this,
                menu_selector(SpamPlayLayer::onCycleDirection)
            );
            dirBtn->setPosition({-34.f, 0.f});

            auto menu = CCMenu::create();
            menu->setPosition({winSize.width - 75.f, winSize.height - 28.f});
            menu->setZOrder(100);
            menu->addChild(toggleBtn);
            menu->addChild(dirBtn);
            this->addChild(menu);

            m_fields->m_spamBtn = toggleBtn;
            m_fields->m_dirBtn = dirBtn;
        }

        return true;
    }

    void onToggleSpam(CCObject*) {
        bool current = Mod::get()->getSettingValue<bool>("enable-spam");
        bool nextState = !current;
        Mod::get()->setSettingValue<bool>("enable-spam", nextState);

        if (m_fields->m_spamBtn) {
            auto newSprite = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_playBtn2_001.png",
                0.75f,
                nextState ? CircleBaseColor::Green : CircleBaseColor::Gray,
                CircleBaseSize::Small
            );
            newSprite->setScale(0.65f);
            m_fields->m_spamBtn->setNormalImage(newSprite);
        }
    }

    void onCycleDirection(CCObject*) {
        auto current = Mod::get()->getSettingValue<std::string>("direction");
        std::string nextDir = "Straight";

        if (current == "Straight") nextDir = "Up";
        else if (current == "Up") nextDir = "Down";
        else nextDir = "Straight";

        Mod::get()->setSettingValue<std::string>("direction", nextDir);

        if (m_fields->m_dirBtn) {
            m_fields->m_dirBtn->setNormalImage(this->makeDirSprite(nextDir));
        }
    }

    void levelComplete() {
        if (Mod::get()->getSettingValue<bool>("safe-mode")) {
            FLAlertLayer::create(
                "Safe Mode Activo",
                "Nivel completado en <cg>Safe Mode</c>. No se guardo el progreso.",
                "OK"
            )->show();
            this->resetLevel();
            return;
        }
        PlayLayer::levelComplete();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (Mod::get()->getSettingValue<bool>("safe-mode") && m_level) {
            int oldPercent = m_level->m_normalPercent;
            PlayLayer::destroyPlayer(player, object);
            m_level->m_normalPercent = oldPercent;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }
};
