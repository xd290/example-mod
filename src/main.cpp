#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

struct FastObj {
    CCRect rect;
    GameObjectType type;
};

struct SimState {
    CCPoint pos;
    float velY, gravDir, speedMult;
    bool onGround, isShip, isBird, isDart, isBall, isSpider, isSwing;
};

struct SearchBranch {
    std::vector<bool> actions;
    SimState state;
    int score = 0;
    bool dead = false;
};

static std::vector<FastObj> collectNearbyObjects(GJBaseGameLayer* layer, CCPoint playerPos) {
    std::vector<FastObj> list;
    if (!layer || !layer->m_objects) return list;
    list.reserve(64);

    for (auto gameObj : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!gameObj || !gameObj->isVisible()) continue;
        CCPoint p = gameObj->getPosition();
        if (p.x < playerPos.x - 30.0f || p.x > playerPos.x + 450.0f) continue;

        auto type = gameObj->m_objectType;
        if (type == GameObjectType::Decoration) continue;

        list.push_back({ gameObj->getObjectRect(), type });
    }
    return list;
}

static void evaluateStepFast(std::vector<FastObj> const& objs, SimState& st, float radius, bool& hitHazard, bool& hitOrb) {
    if (st.pos.y <= 15.0f) {
        st.pos.y = 15.0f; st.velY = 0.0f; st.onGround = true;
        return;
    }
    if (st.pos.y >= 335.0f && (st.isShip || st.isBird || st.isDart || st.isSwing)) {
        st.pos.y = 335.0f; st.velY = 0.0f;
    }

    for (auto const& obj : objs) {
        CCRect r = obj.rect;
        if (st.pos.x < r.origin.x - radius || st.pos.x > r.origin.x + r.size.width + radius) continue;
        if (st.pos.y < r.origin.y - radius || st.pos.y > r.origin.y + r.size.height + radius) continue;

        auto type = obj.type;
        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
            hitHazard = true; return;
        }
        if (type == GameObjectType::YellowJumpRing || type == GameObjectType::PinkJumpRing || type == GameObjectType::RedJumpRing ||
            type == GameObjectType::CustomRing || type == GameObjectType::DashRing || type == GameObjectType::DropRing) {
            hitOrb = true;
        }
        if (type == GameObjectType::YellowJumpPad || type == GameObjectType::PinkJumpPad || type == GameObjectType::RedJumpPad) {
            st.velY = 735.0f * st.gravDir; st.onGround = false;
        }
        if (type == GameObjectType::GravityPad || type == GameObjectType::InverseGravityPortal) st.gravDir = -1.0f;
        else if (type == GameObjectType::NormalGravityPortal) st.gravDir = 1.0f;

        if (type == GameObjectType::ShipPortal) { st.isShip = true; st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::CubePortal) { st.isShip = st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::BallPortal) { st.isBall = true; st.isShip = st.isBird = st.isDart = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::UfoPortal) { st.isBird = true; st.isShip = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::WavePortal) { st.isDart = true; st.isShip = st.isBird = st.isBall = st.isSpider = st.isSwing = false; }

        if (type == GameObjectType::Solid || type == GameObjectType::Slope) {
            float topEdge = r.origin.y + r.size.height;
            float botEdge = r.origin.y;
            float centerY = r.origin.y + r.size.height * 0.5f;

            if (st.gravDir > 0 && st.pos.y >= centerY && st.velY <= 75.0f) {
                st.pos.y = topEdge + radius * 0.5f;
                st.velY = 0.0f;
                st.onGround = true;
            } else if (st.gravDir < 0 && st.pos.y <= centerY && st.velY >= -75.0f) {
                st.pos.y = botEdge - radius * 0.5f;
                st.velY = 0.0f;
                st.onGround = true;
            } else {
                hitHazard = true; return;
            }
        }
    }
}
static void stepPhysics(std::vector<FastObj> const& objs, SimState& st, bool hold, bool justPressed, float radius, bool& died, int& bonusScore) {
    float dt = 1.0f / 60.0f;
    float speedX = 311.58f * st.speedMult;
    bool isFlying = st.isShip || st.isBird || st.isDart || st.isSwing;

    bool hazard = false, orb = false;
    evaluateStepFast(objs, st, radius, hazard, orb);
    if (hazard) { died = true; return; }

    if (justPressed || (hold && st.onGround && !isFlying)) {
        if (orb || st.onGround) {
            if (orb) bonusScore += 15;
            if (st.isBall || st.isSpider) { st.gravDir = -st.gravDir; st.velY = 245.0f * st.gravDir; }
            else { st.velY = 600.0f * st.gravDir; }
            st.onGround = false;
        } else if (st.isBird && justPressed) { st.velY = 445.0f * st.gravDir; }
        else if (st.isSwing && justPressed) { st.gravDir = -st.gravDir; }
    }

    st.pos.x += speedX * dt;
    st.onGround = false;

    if (st.isDart) {
        st.velY = speedX * (hold ? 1.0f : -1.0f) * st.gravDir;
        st.pos.y += st.velY * dt;
    } else if (st.isShip || st.isSwing) {
        float accel = (hold ? 1200.0f : -1020.0f) * st.gravDir;
        st.velY = std::clamp(st.velY + accel * dt, -460.0f, 460.0f);
        st.pos.y += st.velY * dt;
        // Premia mantener vuelo estable lejos de extremos
        if (st.pos.y > 45.0f && st.pos.y < 290.0f) bonusScore += 2;
    } else {
        st.velY = std::clamp(st.velY - 2700.0f * st.gravDir * dt, -820.0f, 820.0f);
        st.pos.y += st.velY * dt;
    }
}

static bool decideNextAction(GJBaseGameLayer* layer, PlayerObject* player, int horizonSteps) {
    auto nearby = collectNearbyObjects(layer, player->getPosition());

    SimState initial {
        player->getPosition(), static_cast<float>(player->m_yVelocity) * 60.0f,
        player->m_isUpsideDown ? -1.0f : 1.0f, player->m_playerSpeed, player->m_isOnGround,
        player->m_isShip, player->m_isBird, player->m_isDart, player->m_isBall, player->m_isSpider, player->m_isSwing
    };
    float radius = player->m_vehicleSize * 11.5f;

    SearchBranch root;
    root.state = initial;
    std::vector<SearchBranch> beam = { root };

    for (int step = 0; step < horizonSteps; ++step) {
        std::vector<SearchBranch> candidates;
        // Reaccion instantanea en los primeros 4 frames y luego cada 2 frames
        bool branchPoint = (step < 4) || (step % 2 == 0);

        for (auto const& branch : beam) {
            if (branch.dead) { candidates.push_back(branch); continue; }
            bool lastAction = branch.actions.empty() ? false : branch.actions.back();

            bool options[] = { false, true };
            int count = branchPoint ? 2 : 1;
            if (!branchPoint) options[0] = lastAction;

            for (int o = 0; o < count; ++o) {
                bool act = options[o];
                SearchBranch next = branch;
                next.actions.push_back(act);
                bool died = false;
                int bonus = 0;
                stepPhysics(nearby, next.state, act, act && !lastAction, radius, died, bonus);
                if (died) next.dead = true;
                else next.score += 12 + bonus + (!act ? 1 : 0);
                candidates.push_back(std::move(next));
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](SearchBranch const& a, SearchBranch const& b) {
            return (a.dead != b.dead) ? !a.dead : (a.score > b.score);
        });
        if (candidates.size() > 12) candidates.resize(12);
        beam = std::move(candidates);
        if (beam.front().dead) break;
    }
    return !beam.front().actions.empty() ? beam.front().actions.front() : false;
}
}



class $modify(TrajBotGameLayer, GJBaseGameLayer) {
    struct Fields {
        bool m_holding = false;
    };

    void update(float dt) {
        GJBaseGameLayer::update(dt);
        auto playLayer = PlayLayer::get();
        if (!playLayer || !m_player1) return;

        bool botEnabled = Mod::get()->getSettingValue<bool>("enable-bot");
        if (!botEnabled) {
            if (m_fields->m_holding) { this->handleButton(false, 1, true); m_fields->m_holding = false; }
            return;
        }

        int steps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("lookahead"));
        bool shouldHold = decideNextAction(this, m_player1, steps);

        if (shouldHold != m_fields->m_holding) {
            m_fields->m_holding = shouldHold;
            this->handleButton(shouldHold, 1, true);
        }
    }
};

class $modify(TrajBotPlayLayer, PlayLayer) {
    struct Fields {
        CCMenuItemSpriteExtra* m_botBtn = nullptr;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (Mod::get()->getSettingValue<bool>("show-button")) {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            bool active = Mod::get()->getSettingValue<bool>("enable-bot");
            auto sprite = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_playBtn2_001.png", 0.75f, active ? CircleBaseColor::Cyan : CircleBaseColor::Gray, CircleBaseSize::Small
            );
            sprite->setScale(0.65f);
            auto btn = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(TrajBotPlayLayer::onToggleBot));
            auto menu = CCMenu::create();
            menu->setPosition({winSize.width - 75.f, winSize.height - 28.f});
            menu->setZOrder(100);
            menu->addChild(btn);
            this->addChild(menu);
            m_fields->m_botBtn = btn;
        }
        return true;
    }

    void onToggleBot(CCObject*) {
        bool nextState = !Mod::get()->getSettingValue<bool>("enable-bot");
        Mod::get()->setSettingValue<bool>("enable-bot", nextState);
        if (m_fields->m_botBtn) {
            auto newSprite = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_playBtn2_001.png", 0.75f, nextState ? CircleBaseColor::Cyan : CircleBaseColor::Gray, CircleBaseSize::Small
            );
            newSprite->setScale(0.65f);
            m_fields->m_botBtn->setNormalImage(newSprite);
        }
    }

    void levelComplete() {
        if (Mod::get()->getSettingValue<bool>("safe-mode")) {
            FLAlertLayer::create("Safe Mode Activo", "Nivel completado en <cg>Safe Mode</c>. No se guardo el progreso.", "OK")->show();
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
