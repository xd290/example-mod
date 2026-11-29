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
    int id;
};

struct SimState {
    CCPoint pos;
    float velY, gravDir, speedMult;
    bool onGround, isShip, isBird, isDart, isBall, isSpider, isSwing, isMini;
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
    list.reserve(80);
    for (auto gameObj : CCArrayExt<GameObject*>(layer->m_objects)) {
        if (!gameObj || !gameObj->isVisible()) continue;
        CCPoint p = gameObj->getPosition();
        if (p.x < playerPos.x - 35.0f || p.x > playerPos.x + 480.0f) continue;
        auto type = gameObj->m_objectType;
        if (type == GameObjectType::Decoration) continue;
        list.push_back({ gameObj->getObjectRect(), type, gameObj->m_objectID });
    }
    return list;
}

static void applyPortalID(SimState& st, int id) {
    switch (id) {
        case 12: case 745: st.isShip = st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; break;
        case 13: st.isShip = true; st.isBird = st.isDart = st.isBall = st.isSpider = st.isSwing = false; break;
        case 47: st.isBall = true; st.isShip = st.isBird = st.isDart = st.isSpider = st.isSwing = false; break;
        case 111: st.isBird = true; st.isShip = st.isDart = st.isBall = st.isSpider = st.isSwing = false; break;
        case 660: st.isDart = true; st.isShip = st.isBird = st.isBall = st.isSpider = st.isSwing = false; break;
        case 1331: st.isSpider = true; st.isShip = st.isBird = st.isDart = st.isBall = st.isSwing = false; break;
        case 1933: st.isSwing = true; st.isShip = st.isBird = st.isDart = st.isBall = st.isSpider = false; break;
        case 10: st.gravDir = 1.0f; break;
        case 11: st.gravDir = -1.0f; break;
        case 99: st.isMini = false; break;
        case 101: st.isMini = true; break;
        case 200: st.speedMult = 0.7f; break;
        case 201: st.speedMult = 0.9f; break;
        case 202: st.speedMult = 1.1f; break;
        case 203: st.speedMult = 1.3f; break;
        case 1334: st.speedMult = 1.6f; break;
        default: break;
    }
}

static void evaluateSubStep(std::vector<FastObj> const& objs, SimState& st, float baseRadius, bool& hitHazard, bool& hitOrb) {
    float radius = st.isMini ? (baseRadius * 0.6f) : baseRadius;
    if (st.pos.y <= 15.0f) {
        st.pos.y = 15.0f; st.velY = 0.0f;
        if (!st.isDart) st.onGround = true;
        return;
    }
    if (st.pos.y >= 335.0f && (st.isShip || st.isBird || st.isDart || st.isSwing)) {
        st.pos.y = 335.0f; st.velY = 0.0f;
    }
    for (auto const& obj : objs) {
        CCRect r = obj.rect;
        if (st.pos.x < r.origin.x - radius || st.pos.x > r.origin.x + r.size.width + radius) continue;
        if (st.pos.y < r.origin.y - radius || st.pos.y > r.origin.y + r.size.height + radius) continue;
        applyPortalID(st, obj.id);
        auto type = obj.type;
        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) { hitHazard = true; return; }
        if (type == GameObjectType::YellowJumpRing || type == GameObjectType::PinkJumpRing || type == GameObjectType::RedJumpRing ||
            type == GameObjectType::CustomRing || type == GameObjectType::DashRing || type == GameObjectType::DropRing) hitOrb = true;
        if (type == GameObjectType::YellowJumpPad || type == GameObjectType::PinkJumpPad || type == GameObjectType::RedJumpPad) {
            st.velY = 740.0f * st.gravDir; st.onGround = false;
        }
        if (type == GameObjectType::GravityPad) st.gravDir = -st.gravDir;
        if (type == GameObjectType::Solid || type == GameObjectType::Slope) {
            if (st.isDart) { hitHazard = true; return; }
            float topEdge = r.origin.y + r.size.height;
            float botEdge = r.origin.y;
            float centerY = r.origin.y + r.size.height * 0.5f;
            if (st.gravDir > 0 && st.pos.y >= centerY && st.velY <= 90.0f) {
                st.pos.y = topEdge + radius * 0.45f; st.velY = 0.0f; st.onGround = true;
            } else if (st.gravDir < 0 && st.pos.y <= centerY && st.velY >= -90.0f) {
                st.pos.y = botEdge - radius * 0.45f; st.velY = 0.0f; st.onGround = true;
            } else if ((st.isShip || st.isBird) && st.pos.y < centerY && st.velY > 0) {
                st.pos.y = botEdge - radius * 0.5f; st.velY = 0.0f;
            } else { hitHazard = true; return; }
        }
    }
}static void stepFrame240(std::vector<FastObj> const& objs, SimState& st, bool hold, bool justPressed, float baseRadius, bool& died, int& bonus) {
    float subDt = 1.0f / 240.0f;
    float speedX = 311.58f * st.speedMult;
    for (int sub = 0; sub < 4; ++sub) {
        bool hazard = false, orb = false;
        evaluateSubStep(objs, st, baseRadius, hazard, orb);
        if (hazard) { died = true; return; }
        bool subClick = (sub == 0) && justPressed;
        bool isFlying = st.isShip || st.isBird || st.isDart || st.isSwing;
        if (subClick || (hold && st.onGround && !isFlying)) {
            if (orb || st.onGround) {
                if (orb) bonus += 18;
                if (st.isBall || st.isSpider) { st.gravDir = -st.gravDir; st.velY = 230.0f * st.gravDir; }
                else { st.velY = (st.isMini ? 495.0f : 595.0f) * st.gravDir; }
                st.onGround = false;
            } else if (st.isBird && subClick) st.velY = (st.isMini ? 375.0f : 435.0f) * st.gravDir;
            else if (st.isSwing && subClick) st.gravDir = -st.gravDir;
        }
        st.pos.x += speedX * subDt;
        st.onGround = false;
        if (st.isDart) {
            st.velY = speedX * (st.isMini ? 2.0f : 1.0f) * (hold ? 1.0f : -1.0f) * st.gravDir;
            st.pos.y += st.velY * subDt;
        } else if (st.isShip) {
            st.velY = std::clamp(st.velY + (hold ? 1140.0f : -980.0f) * st.gravDir * subDt, -440.0f, 440.0f);
            st.pos.y += st.velY * subDt;
        } else if (st.isSwing) {
            st.velY = std::clamp(st.velY - 1050.0f * st.gravDir * subDt, -450.0f, 450.0f);
            st.pos.y += st.velY * subDt;
        } else if (st.isBird) {
            st.velY = std::clamp(st.velY - 2100.0f * st.gravDir * subDt, -650.0f, 650.0f);
            st.pos.y += st.velY * subDt;
        } else {
            st.velY = std::clamp(st.velY - 2690.0f * st.gravDir * subDt, -820.0f, 820.0f);
            st.pos.y += st.velY * subDt;
        }
    }
    if (st.pos.y > 40.0f && st.pos.y < 295.0f) bonus += 2;
}

static bool decideNextAction(GJBaseGameLayer* layer, PlayerObject* player, int horizonSteps) {
    auto nearby = collectNearbyObjects(layer, player->getPosition());
    SimState initial {
        player->getPosition(), static_cast<float>(player->m_yVelocity) * 60.0f,
        player->m_isUpsideDown ? -1.0f : 1.0f, player->m_playerSpeed, player->m_isOnGround,
        player->m_isShip, player->m_isBird, player->m_isDart, player->m_isBall, player->m_isSpider,
        player->m_isSwing, player->m_vehicleSize < 0.8f
    };
    SearchBranch root;
    root.state = initial;
    std::vector<SearchBranch> beam = { root };
    for (int step = 0; step < horizonSteps; ++step) {
        std::vector<SearchBranch> candidates;
        bool branchPoint = (step < 6) || (step % 2 == 0);
        for (auto const& branch : beam) {
            if (branch.dead) { candidates.push_back(branch); continue; }
            bool lastAction = branch.actions.empty() ? false : branch.actions.back();
            int count = branchPoint ? 2 : 1;
            for (int o = 0; o < count; ++o) {
                bool act = branchPoint ? (o == 1) : lastAction;
                SearchBranch next = branch;
                next.actions.push_back(act);
                bool died = false;
                int bonus = 0;
                stepFrame240(nearby, next.state, act, act && !lastAction, 11.2f, died, bonus);
                if (died) next.dead = true;
                else next.score += 12 + bonus + (!act ? 1 : 0);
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
    return !beam.front().actions.empty() ? beam.front().actions.front() : false;
}

class $modify(TrajBotGameLayer, GJBaseGameLayer) {
    struct Fields { bool m_holding = false; };
    void update(float dt) {
        GJBaseGameLayer::update(dt);
        if (!PlayLayer::get() || !m_player1) return;
        if (!Mod::get()->getSettingValue<bool>("enable-bot")) {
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
    struct Fields { CCMenuItemSpriteExtra* m_botBtn = nullptr; };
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

