#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

// Hook en la física del juego para ejecutar el spam
class $modify(SpamGameLayer, GJBaseGameLayer) {
    struct Fields {
        float m_timer = 0.0f;
        bool m_isPressed = false;
    };

    void update(float dt) {
        GJBaseGameLayer::update(dt);

        // Solo ejecutamos si estamos en un PlayLayer (jugando un nivel) y el spam está activo
        auto playLayer = PlayLayer::get();
        if (!playLayer) return;

        bool spamEnabled = Mod::get()->getSettingValue<bool>("enable-spam");
        
        if (!spamEnabled) {
            if (m_fields->m_isPressed) {
                this->releaseButton(1, true);
                m_fields->m_isPressed = false;
            }
            m_fields->m_timer = 0.0f;
            return;
        }

        // Calculamos el intervalo según los CPS configurados
        int64_t cps = Mod::get()->getSettingValue<int64_t>("cps");
        if (cps < 1) cps = 1;
        
        // Cada ciclo completo (presionar + soltar) toma 1.0 / cps segundos
        float halfInterval = 0.5f / static_cast<float>(cps);

        m_fields->m_timer += dt;
        if (m_fields->m_timer >= halfInterval) {
            m_fields->m_timer = 0.0f;
            m_fields->m_isPressed = !m_fields->m_isPressed;

            if (m_fields->m_isPressed) {
                this->pushButton(1, true);
            } else {
                this->releaseButton(1, true);
            }
        }
    }
};

// Hook en PlayLayer para el Safe Mode y el botón rápido en pantalla
class $modify(SpamPlayLayer, PlayLayer) {
    struct Fields {
        CCMenuItemSpriteExtra* m_spamBtn = nullptr;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;

        if (Mod::get()->getSettingValue<bool>("show-button")) {
            auto winSize = CCDirector::sharedDirector()->getWinSize();

            // Creamos un botón circular usando sprites nativos de GD
            bool active = Mod::get()->getSettingValue<bool>("enable-spam");
            auto sprite = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_playBtn2_001.png",
                0.75f,
                active ? CircleBaseColor::Green : CircleBaseColor::Gray,
                CircleBaseSize::Small
            );
            sprite->setScale(0.65f);

            auto btn = CCMenuItemSpriteExtra::create(
                sprite,
                this,
                menu_selector(SpamPlayLayer::onToggleSpam)
            );

            auto menu = CCMenu::create();
            menu->setPosition({winSize.width - 75.f, winSize.height - 28.f});
            menu->setZOrder(100);
            menu->addChild(btn);
            this->addChild(menu);

            m_fields->m_spamBtn = btn;
        }

        return true;
    }

    void onToggleSpam(CCObject*) {
        bool current = Mod::get()->getSettingValue<bool>("enable-spam");
        bool nextState = !current;
        Mod::get()->setSettingValue<bool>("enable-spam", nextState);

        // Actualizamos el color del botón (Verde = Activo, Gris = Apagado)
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

    // Safe Mode: Bloquea que el nivel se marque como completado
    void levelComplete() {
        if (Mod::get()->getSettingValue<bool>("safe-mode")) {
            // Mostramos un aviso visual rápido en pantalla y reiniciamos el nivel sin guardar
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
