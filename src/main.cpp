#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

// Convierte el ajuste de texto en el PlayerButton real de GD
static PlayerButton getSelectedButton() {
    auto dir = Mod::get()->getSettingValue<std::string>("direction");
    if (dir == "Left") return PlayerButton::Left;
    if (dir == "Right") return PlayerButton::Right;
    return PlayerButton::Jump;
}

class $modify(SpamGameLayer, GJBaseGameLayer) {
    struct Fields {
        float m_timer = 0.0f;
        bool m_isPressed = false;
        PlayerButton m_lastBtn = PlayerButton::Jump;
    };

    void update(float dt) {
        GJBaseGameLayer::update(dt);

        auto playLayer = PlayLayer::get();
        if (!playLayer || !m_player1) return;

        bool spamEnabled = Mod::get()->getSettingValue<bool>("enable-spam");
        PlayerButton currentBtn = getSelectedButton();

        // Si se apaga el spam o cambias de direccion mientras estaba presionado, soltamos el boton anterior
        if (!spamEnabled || m_fields->m_lastBtn != currentBtn) {
            if (m_fields->m_isPressed) {
                m_player1->releaseButton(m_fields->m_lastBtn);
                m_fields->m_isPressed = false;
            }
            m_fields->m_lastBtn = currentBtn;
            if (!spamEnabled) {
                m_fields->m_timer = 0.0f;
                return;
            }
        }

        int64_t cps = Mod::get()->getSettingValue<int64_t>("cps");
        if (cps < 1) cps = 1;
        
        float halfInterval = 0.5f / static_cast<float>(cps);

        m_fields->m_timer += dt;
        if (m_fields->m_timer >= halfInterval) {
            m_fields->m_timer = 0.0f;
            m_fields->m_isPressed = !m_fields->m_isPressed;

            if (m_fields->m_isPressed) {
                m_player1->pushButton(currentBtn);
            } else {
                m_player1->releaseButton(currentBtn);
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
        float rotation = 90.f; // Apunta arriba (Salto)

        if (dir == "Left") {
            color = CircleBaseColor::Cyan;
            rotation = 0.f; // Apunta izquierda
        } else if (dir == "Right") {
            color = CircleBaseColor::Pink;
            rotation = 180.f; // Apunta derecha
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

            // Boton 1: Encender / Apagar Spam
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

            // Boton 2: Cambiar direccion (Arriba = Salto, Izquierda, Derecha)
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
        std::string nextDir = "Jump";

        if (current == "Jump") nextDir = "Left";
        else if (current == "Left") nextDir = "Right";
        else nextDir = "Jump";

        Mod::get()->setSettingValue<std::string>("direction", nextDir);

        if (m_fields->m_dirBtn) {
            m_fields->m_dirBtn->setNormalImage(this->makeDirSprite(nextDir));
        }
    }

    // Safe Mode: Bloquea que el nivel se marque como completado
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

    // Safe Mode: Evita que se guarde un nuevo récord de porcentaje al morir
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
