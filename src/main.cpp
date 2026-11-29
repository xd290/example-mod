#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

struct SimState {
    CCPoint pos;
    float velY, gravDir, speedMult;
    bool onGround, isShip, isBird, isDart, isBall, isSpider, isSwing;
};

struct SearchBranch {
    std::vector<CCPoint> path;
    std::vector<bool> actions;
    SimState state;
    int score = 0;
    bool dead = false;
};

static void evaluateStep(GJBaseGameLayer* layer, SimState& st, float radius, bool& hitHazard, bool& hitOrb) {
    if (!layer || !layer->m_objects) return;
    if (st.pos.y <= 15.0f) {
        st.pos.y = 15.0f; st.velY = 0.0f; st.onGround = true;
        return;
    }

    for (auto gameObj : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!gameObj || !gameObj->isVisible()) continue;

        CCPoint objPos = gameObj->getPosition();
        if (std::abs(objPos.x - st.pos.x) > 85.0f || std::abs(objPos.y - st.pos.y) > 85.0f) continue;

        auto rect = gameObj->getObjectRect();
        rect.origin.x -= radius * 0.55f;
        rect.origin.y -= radius * 0.55f;
        rect.size.width += radius * 1.1f;
        rect.size.height += radius * 1.1f;

        if (!rect.containsPoint(st.pos)) continue;
        auto type = gameObj->m_objectType;

        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) { hitHazard = true; return; }
        if (type == GameObjectType::YellowJumpRing || type == GameObjectType::PinkJumpRing || type == GameObjectType::RedJumpRing ||
            type == GameObjectType::BlueJumpRing || type == GameObjectType::GreenJumpRing || type == GameObjectType::BlackJumpRing ||
            type == GameObjectType::CustomRing || type == GameObjectType::DashRing || type == GameObjectType::DropRing) {
            hitOrb = true;
        }
        if (type == GameObjectType::YellowJumpPad || type == GameObjectType::PinkJumpPad || type == GameObjectType::RedJumpPad) {
            st.velY = 720.0f * st.gravDir; st.onGround = false;
        }
        if (type == GameObjectType::GravityPad || type == GameObjectType::InverseGravityPortal) st.gravDir = -1.0f;
        else if (type == GameObjectType::NormalGravityPortal) st.gravDir = 1.0f;

        if (type == GameObjectType::ShipPortal) { st.isShip = true; st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::CubePortal) { st.isShip = st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::BallPortal) { st.isBall = true; st.isShip = st.isBird = st.isDart = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::UfoPortal) { st.isBird = true; st.isShip = st.isDart = st.isBall = st.isSpider = st.isSwing = false; }
        else if (type == GameObjectType::WavePortal) { st.isDart = true; st.isShip = st.isBird = st.isBall = st.isSpider = st.isSwing = false; }

        if (type == GameObjectType::Solid || type == GameObjectType::Slope) {
            float topEdge = rect.origin.y + rect.size.height;
            float botEdge = rect.origin.y;
            if (st.gravDir > 0 && st.velY <= 0 && st.pos.y >= topEdge - 10.0f) {
                st.pos.y = topEdge; st.velY = 0.0f; st.onGround = true;
            } else if (st.gravDir < 0 && st.velY >= 0 && st.pos.y <= botEdge + 10.0f) {
                st.pos.y = botEdge; st.velY = 0.0f; st.onGround = true;
            } else if (st.isDart || st.pos.x < rect.origin.x + 8.0f) {
                hitHazard = true; return;
            }
        }
    }
}

static void stepPhysics(GJBaseGameLayer* layer, SimState& st, bool hold, bool justPressed, float radius, bool& died) {
    float dt = 1.0f / 60.0f;
    float speedX = 311.58f * st.speedMult;
    bool isFlying = st.isShip || st.isBird || st.isDart || st.isSwing;

    bool hazard = false, orb = false;
    evaluateStep(layer, st, radius, hazard, orb);
    if (hazard) { died = true; return; }

    if (justPressed || (hold && st.onGround && !isFlying)) {
        if (orb || st.onGround) {
            if (st.isBall || st.isSpider) { st.gravDir = -st.gravDir; st.velY = 230.0f * st.gravDir; }
            else { st.velY = 585.0f * st.gravDir; }
            st.onGround = false;
        } else if (st.isBird && justPressed) { st.velY = 435.0f * st.gravDir; }
        else if (st.isSwing && justPressed) { st.gravDir = -st.gravDir; }
    }

    st.pos.x += speedX * dt;
    st.onGround = false;

    if (st.isDart) {
        st.velY = speedX * (hold ? 1.0f : -1.0f) * st.gravDir;
        st.pos.y += st.velY * dt;
    } else if (st.isShip || st.isSwing) {
        float accel = (hold ? 1160.0f : -990.0f) * st.gravDir;
        st.velY = std::clamp(st.velY + accel * dt, -460.0f, 460.0f);
        st.pos.y += st.velY * dt;
    } else {
        st.velY = std::clamp(st.velY - 2680.0f * st.gravDir * dt, -820.0f, 820.0f);
        st.pos.y += st.velY * dt;
    }
}
static SearchBranch findBestRoute(GJBaseGameLayer* layer, PlayerObject* player, int horizonSteps) {
    SimState initial {
        player->getPosition(), static_cast<float>(player->m_yVelocity) * 60.0f,
        player->m_isUpsideDown ? -1.0f : 1.0f, player->m_playerSpeed, player->m_isOnGround,
        player->m_isShip, player->m_isBird, player->m_isDart, player->m_isBall, player->m_isSpider, player->m_isSwing
    };
    float radius = player->m_vehicleSize * 11.5f;

    SearchBranch root;
    root.state = initial;
    root.path.push_back(initial.pos);

    std::vector<SearchBranch> beam = { root };
    for (int step = 0; step < horizonSteps; ++step) {
        std::vector<SearchBranch> candidates;
        for (auto const& branch : beam) {
            if (branch.dead) { candidates.push_back(branch); continue; }
            bool branchPoint = (step % 3 == 0);
            bool lastAction = branch.actions.empty() ? false : branch.actions.back();

            bool options[2] = { false, true };
            int count = branchPoint ? 2 : 1;
            if (!branchPoint) options[0] = lastAction;

            for (int o = 0; o < count; ++o) {
                bool act = options[o];
                SearchBranch next = branch;
                next.actions.push_back(act);
                bool died = false;
                stepPhysics(layer, next.state, act, act && !lastAction, radius, died);
                next.path.push_back(next.state.pos);
                if (died) next.dead = true;
                else next.score += 10 + (!act ? 1 : 0);
                candidates.push_back(std::move(next));
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](SearchBranch const& a, SearchBranch const& b) {
            return (a.dead != b.dead) ? !a.dead : (a.score > b.score);
        });
        if (candidates.size() > 14) candidates.resize(14);
        beam = std::move(candidates);
        if (beam.front().dead) break;
    }
    return beam.front();
}

class $modify(TrajBotGameLayer, GJBaseGameLayer) {
    struct Fields {
        CCDrawNode* m_drawNode = nullptr;
        bool m_holding = false;
    };

    void update(float dt) {
        GJBaseGameLayer::update(dt);
        auto playLayer = PlayLayer::get();
        if (!playLayer || !m_player1) return;

        if (!m_fields->m_drawNode && m_objectLayer) {
            auto draw = CCDrawNode::create();
            draw->setZOrder(999);
            m_objectLayer->addChild(draw);
            m_fields->m_drawNode = draw;
        }

        bool botEnabled = Mod::get()->getSettingValue<bool>("enable-bot");
        bool showTraj = Mod::get()->getSettingValue<bool>("show-trajectory");
        int steps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("lookahead"));

        if (m_fields->m_drawNode) m_fields->m_drawNode->clear();
        if (!botEnabled && !showTraj) {
            if (m_fields->m_holding) { this->handleButton(false, 1, true); m_fields->m_holding = false; }
            return;
        }

        auto bestRoute = findBestRoute(this, m_player1, steps);
        if (showTraj && m_fields->m_drawNode && bestRoute.path.size() > 1) {
            ccColor4F col = bestRoute.dead ? ccc4f(1.0f, 0.25f, 0.25f, 0.9f) : ccc4f(0.15f, 1.0f, 0.45f, 0.9f);
            for (size_t i = 1; i < bestRoute.path.size(); ++i) {
                m_fields->m_drawNode->drawSegment(bestRoute.path[i - 1], bestRoute.path[i], 1.8f, col);
            }
        }

        if (!botEnabled) {
            if (m_fields->m_holding) { this->handleButton(false, 1, true); m_fields->m_holding = false; }
            return;
        }

        bool shouldHold = !bestRoute.actions.empty() ? bestRoute.actions[0] : false;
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
