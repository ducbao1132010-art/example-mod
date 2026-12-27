#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <cmath>

using namespace geode::prelude;

std::string getLevelSaveKey(GJGameLevel* level) {
    if (!level) return "";
    if (level->m_levelID.value() > 0) {
        return fmt::format("dec-best-id-{}", level->m_levelID.value());
    }
    return fmt::format("dec-best-local-{}-{}", level->m_levelName, level->m_levelRev);
}

int getBestTenths(GJGameLevel* level) {
    if (!level) return 0;
    int vanillaTenths = level->m_normalPercent.value() * 10;
    std::string key = getLevelSaveKey(level);
    if (key.empty()) return vanillaTenths;

    int savedTenths = Mod::get()->getSavedValue<int>(key, 0);
    return std::max(vanillaTenths, savedTenths);
}

// Quét tìm đúng label chứa số % của Normal Mode (nằm trên thanh bar xanh)
void applyDecimalToMenuLabel(CCLayer* layer, GJGameLevel* level) {
    if (!layer || !level) return;
    int bestTenths = getBestTenths(level);
    if (bestTenths <= 0) return;

    std::string formatted = (bestTenths >= 1000)
        ? "100%"
        : fmt::format("{:.1f}%", bestTenths / 10.0f);

    std::string targetVanillaStr = fmt::format("{}%", level->m_normalPercent.value());

    // Tìm tất cả CCLabelBMFont trong layer, cái nào đang hiện đúng số "X%" của Normal Mode thì đổi thành "X.Y%"
    for (auto* child : CCArrayExt<CCNode*>(layer->getChildren())) {
        if (auto* lbl = typeinfo_cast<CCLabelBMFont*>(child)) {
            std::string text = lbl->getString();
            if (text == targetVanillaStr) {
                lbl->setString(formatted.c_str());
                break; // Chỉ đổi đúng 1 nhãn đầu tiên (Normal Mode), không đụng vào Practice Mode (0%)
            }
        }
    }
}

// 1. Xử lý trong lúc chơi
class $modify(DecimalPlayLayer, PlayLayer) {
    struct Fields {
        int m_newBestTenths = 0;
    };

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // Tính phần trăm thực tế trực tiếp từ vị trí X của nhân vật và chiều dài màn chơi
        float rawPercent = 0.0f;
        if (m_player1 && m_levelLength > 0.0f) {
            rawPercent = (m_player1->getPositionX() / m_levelLength) * 100.0f;
        } else {
            rawPercent = this->getCurrentPercent();
        }

        if (rawPercent < 0.0f) rawPercent = 0.0f;
        if (rawPercent > 100.0f) rawPercent = 100.0f;

        int currentTenths = static_cast<int>(std::floor(rawPercent * 10.0f + 0.0005f));
        int oldVanillaInt = m_level ? m_level->m_normalPercent.value() : 0;
        int oldBestTenths = getBestTenths(m_level);

        PlayLayer::destroyPlayer(player, object);

        if (!m_level || m_isPracticeMode || m_isTestMode) return;

        // Chỉ cần hơn kỷ lục cũ đúng 0.1% (1 đơn vị tenths) là kích hoạt New Best
        if (currentTenths > oldBestTenths) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<int>(key, currentTenths);
            }
            m_fields->m_newBestTenths = currentTenths;

            int newVanillaInt = m_level->m_normalPercent.value();
            if (newVanillaInt == oldVanillaInt && currentTenths < 1000) {
                this->showNewBest(true, 0, 0, false, false, false);
            }
        }
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);

        if (m_fields->m_newBestTenths > 0 && m_fields->m_newBestTenths < 1000) {
            std::string decText = fmt::format("{:.1f}%", m_fields->m_newBestTenths / 10.0f);

            for (auto* child : CCArrayExt<CCNode*>(this->getChildren())) {
                if (child->getChildrenCount() > 0) {
                    for (auto* sub : CCArrayExt<CCNode*>(child->getChildren())) {
                        if (auto* lbl = typeinfo_cast<CCLabelBMFont*>(sub)) {
                            std::string s = lbl->getString();
                            if (!s.empty() && std::isdigit(s[0]) && s.find('%') != std::string::npos) {
                                lbl->setString(decText.c_str());
                            }
                        }
                    }
                }
            }
            m_fields->m_newBestTenths = 0;
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (m_level && !m_isPracticeMode && !m_isTestMode) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<int>(key, 1000);
            }
        }
    }
};

// 2. Menu Level Online
class $modify(DecimalLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        applyDecimalToMenuLabel(this, m_level);
        return true;
    }

    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        applyDecimalToMenuLabel(this, m_level);
    }
};

// 3. Menu Level tự tạo
class $modify(DecimalEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        applyDecimalToMenuLabel(this, m_level);
        return true;
    }
};
