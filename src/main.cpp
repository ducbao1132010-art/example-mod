#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <cmath>

using namespace geode::prelude;

std::string getLevelSaveKey(GJGameLevel* level) {
    if (!level) return "";
    if (level->m_levelID.value() > 0) {
        return fmt::format("dec2-best-id-{}", level->m_levelID.value());
    }
    return fmt::format("dec2-best-local-{}-{}", level->m_levelName, level->m_levelRev);
}

int getBestHundredths(GJGameLevel* level) {
    if (!level) return 0;
    int vanillaHundredths = level->m_normalPercent.value() * 100;
    std::string key = getLevelSaveKey(level);
    if (key.empty()) return vanillaHundredths;

    int savedHundredths = Mod::get()->getSavedValue<int>(key, 0);
    return std::max(vanillaHundredths, savedHundredths);
}

bool hasModDecimalRecord(GJGameLevel* level) {
    if (!level) return false;
    std::string key = getLevelSaveKey(level);
    if (key.empty()) return false;
    int savedHundredths = Mod::get()->getSavedValue<int>(key, 0);
    int vanillaHundredths = level->m_normalPercent.value() * 100;
    return savedHundredths > 0 && savedHundredths >= vanillaHundredths;
}

std::string formatHundredths(int hundredths) {
    if (hundredths >= 10000) return "100%";
    return fmt::format("{:.2f}%", hundredths / 100.0f);
}

void updateNewBestPopupLabels(CCNode* node, const std::string& decText) {
    if (!node) return;
    for (auto* child : CCArrayExt<CCNode*>(node->getChildren())) {
        if (auto* lbl = typeinfo_cast<CCLabelBMFont*>(child)) {
            std::string s = lbl->getString();
            if (!s.empty() && std::isdigit(static_cast<unsigned char>(s[0])) && s.find('%') != std::string::npos) {
                lbl->setString(decText.c_str());
            }
        }
        if (child->getChildrenCount() > 0) {
            updateNewBestPopupLabels(child, decText);
        }
    }
}

// 1. Xử lý trong màn chơi
class $modify(Decimal2PlayLayer, PlayLayer) {
    struct Fields {
        int m_liveHundredths = 0;
        int m_newBestHundredths = 0;
        bool m_isDead = false;
    };

    int calcCurrentHundredths() {
        float raw = this->getCurrentPercent();
        if (raw < 0.0f) raw = 0.0f;
        if (raw > 100.0f) raw = 100.0f;
        return static_cast<int>(std::floor(raw * 100.0f + 0.0005f));
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->m_liveHundredths = 0;
        m_fields->m_newBestHundredths = 0;
        m_fields->m_isDead = false;
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();
        if (m_fields->m_isDead) return;

        int hundredths = calcCurrentHundredths();
        m_fields->m_liveHundredths = hundredths;

        if (m_percentageLabel) {
            m_percentageLabel->setString(formatHundredths(hundredths).c_str());
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (object == m_anticheatSpike) {
            PlayLayer::destroyPlayer(player, object);
            return;
        }

        if (!m_fields->m_isDead) {
            // Tính trực tiếp từ getCurrentPercent() ngay lúc va chạm (chạy tốt kể cả khi tắt Show Percentage)
            int nowHundredths = calcCurrentHundredths();
            if (nowHundredths > 0) {
                m_fields->m_liveHundredths = nowHundredths;
            }
            m_fields->m_isDead = true;
        }

        int currentHundredths = m_fields->m_liveHundredths;
        int oldVanillaInt = m_level ? m_level->m_normalPercent.value() : 0;
        int oldBestHundredths = getBestHundredths(m_level);

        bool isNewDecimalRecord = false;
        if (m_level && !m_isPracticeMode && !m_isTestMode && currentHundredths > oldBestHundredths) {
            isNewDecimalRecord = true;
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<int>(key, currentHundredths);
            }
            m_fields->m_newBestHundredths = currentHundredths;
        }

        PlayLayer::destroyPlayer(player, object);

        if (isNewDecimalRecord) {
            int newVanillaInt = m_level->m_normalPercent.value();
            if (newVanillaInt == oldVanillaInt && currentHundredths < 10000) {
                this->showNewBest(true, 0, 0, false, false, false);
            }
        }
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);

        int targetHundredths = (m_fields->m_newBestHundredths > 0)
            ? m_fields->m_newBestHundredths
            : m_fields->m_liveHundredths;

        if (targetHundredths > 0 && targetHundredths < 10000) {
            std::string decText = formatHundredths(targetHundredths);
            updateNewBestPopupLabels(this, decText);
            m_fields->m_newBestHundredths = 0;
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (m_level && !m_isPracticeMode && !m_isTestMode) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<int>(key, 10000);
            }
        }
    }
};

// Hàm cập nhật số thập phân ngoài menu
void replacePercentLabels(CCNode* root, GJGameLevel* level) {
    if (!root || !level) return;
    if (!hasModDecimalRecord(level)) return;

    int bestHundredths = getBestHundredths(level);
    if (bestHundredths <= 0) return;

    std::string formatted = formatHundredths(bestHundredths);
    std::string targetVanillaStr = fmt::format("{}%", level->m_normalPercent.value());

    for (auto* child : CCArrayExt<CCNode*>(root->getChildren())) {
        if (auto* lbl = typeinfo_cast<CCLabelBMFont*>(child)) {
            if (std::string(lbl->getString()) == targetVanillaStr) {
                lbl->setString(formatted.c_str());
                return;
            }
        }
        if (child->getChildrenCount() > 0) {
            replacePercentLabels(child, level);
        }
    }
}

// 2. Menu Level Online
class $modify(Decimal2LevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        replacePercentLabels(this, m_level);
        return true;
    }
    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        replacePercentLabels(this, m_level);
    }
};

// 3. Menu Level tự tạo
class $modify(Decimal2EditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        replacePercentLabels(this, m_level);
        return true;
    }
};

// 4. Danh sách tìm kiếm Level
class $modify(Decimal2LevelCell, LevelCell) {
    void loadCustomLevelCell() {
        LevelCell::loadCustomLevelCell();
        replacePercentLabels(m_mainLayer, m_level);
    }
};

// 5. Màn hình Pause
class $modify(Decimal2PauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (auto* pl = PlayLayer::get()) {
            replacePercentLabels(this, pl->m_level);
        }
    }
};
