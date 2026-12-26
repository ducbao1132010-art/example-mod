#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <cmath>

using namespace geode::prelude;

// Hàm dùng chung để tạo key lưu trữ và lấy kỷ lục thập phân
std::string getLevelSaveKey(GJGameLevel* level) {
    if (!level) return "";
    if (level->m_levelID > 0) {
        return fmt::format("best-percent-id-{}", level->m_levelID.value());
    }
    return fmt::format("best-percent-local-{}-{}", level->m_levelName, level->m_levelRev);
}

float getSavedDecimalBest(GJGameLevel* level) {
    if (!level) return 0.0f;
    int intBest = level->m_normalPercent.value();
    std::string key = getLevelSaveKey(level);
    if (key.empty()) return static_cast<float>(intBest);

    float savedDec = Mod::get()->getSavedValue<float>(key, static_cast<float>(intBest));
    return std::max(savedDec, static_cast<float>(intBest));
}

// 1. Xử lý trong lúc chơi & bảng thông báo New Best
class $modify(DecimalNewBestPlayLayer, PlayLayer) {
    struct Fields {
        float m_latestDecimalBest = 0.0f;
    };

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        int oldIntBest = m_level ? m_level->m_normalPercent.value() : 0;
        PlayLayer::destroyPlayer(player, object);

        if (!m_level || m_isPracticeMode || m_isTestMode) return;

        float rawPercent = this->getCurrentPercent();
        float currentDec = std::floor(rawPercent * 10.0f) / 10.0f;
        float savedDecBest = getSavedDecimalBest(m_level);

        if (currentDec > savedDecBest + 0.05f) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<float>(key, currentDec);
            }
            m_fields->m_latestDecimalBest = currentDec;

            int newIntBest = static_cast<int>(currentDec);
            // Nếu phần nguyên không đổi, tự kích hoạt bảng New Best
            if (newIntBest == oldIntBest && currentDec < 100.0f) {
                this->showNewBest(true, 0, 0, false, false, false);
            }
        }
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);

        // Tìm dòng chữ phần trăm trên popup New Best vừa hiện và đổi thành số thập phân
        if (m_fields->m_latestDecimalBest > 0.0f) {
            std::string newText = fmt::format("{:.1f}%", m_fields->m_latestDecimalBest);
            for (auto* child : CCArrayExt<CCNode*>(this->getChildren())) {
                // Bảng New Best là một CCLayer hoặc CCNode chứa các CCLabelBMFont
                if (auto* label = typeinfo_cast<CCLabelBMFont*>(child)) {
                    std::string str = label->getString();
                    if (str.find('%') != std::string::npos) {
                        label->setString(newText.c_str());
                    }
                }
                // Quét sâu hơn bên trong node con của popup
                if (child->getChildrenCount() > 0) {
                    for (auto* subChild : CCArrayExt<CCNode*>(child->getChildren())) {
                        if (auto* subLabel = typeinfo_cast<CCLabelBMFont*>(subChild)) {
                            std::string str = subLabel->getString();
                            if (str.find('%') != std::string::npos && str != "New Best!") {
                                subLabel->setString(newText.c_str());
                            }
                        }
                    }
                }
            }
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (m_level && !m_isPracticeMode && !m_isTestMode) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<float>(key, 100.0f);
            }
        }
    }
};

// 2. Hiển thị số thập phân ở Menu của Level Online (LevelInfoLayer)
class $modify(DecimalLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        this->updateDecimalLabel();
        return true;
    }

    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        this->updateDecimalLabel();
    }

    void updateDecimalLabel() {
        if (!m_level) return;
        float decBest = getSavedDecimalBest(m_level);
        if (decBest <= 0.0f || decBest >= 100.0f) return;

        // Geode cung cấp sẵn ID cho node label phần trăm ở LevelInfoLayer
        if (auto* label = typeinfo_cast<CCLabelBMFont*>(this->getChildByID("normal-mode-label"))) {
            label->setString(fmt::format("{:.1f}%", decBest).c_str());
        }
    }
};

// 3. Hiển thị số thập phân ở Menu của Level tự tạo (EditLevelLayer)
class $modify(DecimalEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        
        if (m_level) {
            float decBest = getSavedDecimalBest(m_level);
            if (decBest > 0.0f && decBest < 100.0f) {
                if (auto* label = typeinfo_cast<CCLabelBMFont*>(this->getChildByID("normal-mode-label"))) {
                    label->setString(fmt::format("{:.1f}%", decBest).c_str());
                }
            }
        }
        return true;
    }
};
