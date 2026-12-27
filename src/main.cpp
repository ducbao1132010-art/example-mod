#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <cmath>
#include <cstdlib>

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

std::string formatTenths(int tenths) {
    if (tenths >= 1000) return "100%";
    return fmt::format("{:.1f}%", tenths / 10.0f);
}

// 1. Xử lý trong màn chơi: Thanh tiến trình + Bắt chuẩn 100% số lúc chết + Popup New Best
class $modify(DecimalPlayLayer, PlayLayer) {
    struct Fields {
        int m_liveTenths = 0;
        int m_newBestTenths = 0;
        bool m_isDead = false;
    };

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->m_liveTenths = 0;
        m_fields->m_newBestTenths = 0;
        m_fields->m_isDead = false;
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();

        // Nếu đã chết thì giữ nguyên con số lúc chết, không cập nhật nữa
        if (m_fields->m_isDead) return;

        // Lấy phần trăm chuẩn của GD 2.2 (hàm getCurrentPercent() trong GD 2.2 tính theo thời gian chuẩn của thanh bar)
        float raw = this->getCurrentPercent();
        if (raw < 0.0f) raw = 0.0f;
        if (raw > 100.0f) raw = 100.0f;

        int tenths = static_cast<int>(std::floor(raw * 10.0f + 0.0005f));
        m_fields->m_liveTenths = tenths;

        // Ép thanh phần trăm trên cùng luôn hiển thị 1 chữ số thập phân khớp với m_liveTenths
        if (m_percentageLabel) {
            m_percentageLabel->setString(formatTenths(tenths).c_str());
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // Bỏ qua vật thể chống hack (anticheat spike) ở đầu/cuối màn chơi
        if (object == m_anticheatSpike) {
            PlayLayer::destroyPlayer(player, object);
            return;
        }

        // Chốt cứng con số ngay trước khi chết (chỉ chốt 1 lần nếu chết)
        if (!m_fields->m_isDead) {
            // Ưu tiên đọc trực tiếp từ chữ đang hiển thị trên thanh bar để đảm bảo bạn thấy bao nhiêu thì ghi bấy nhiêu!
            if (m_percentageLabel) {
                std::string barText = m_percentageLabel->getString();
                if (!barText.empty()) {
                    float parsed = std::strtof(barText.c_str(), nullptr);
                    int parsedTenths = static_cast<int>(std::round(parsed * 10.0f));
                    if (parsedTenths > 0 && parsedTenths <= 1000) {
                        m_fields->m_liveTenths = parsedTenths;
                    }
                }
            }
            m_fields->m_isDead = true;
        }

        int currentTenths = m_fields->m_liveTenths;
        int oldVanillaInt = m_level ? m_level->m_normalPercent.value() : 0;
        int oldBestTenths = getBestTenths(m_level);

        PlayLayer::destroyPlayer(player, object);

        if (!m_level || m_isPracticeMode || m_isTestMode) return;

        // Chỉ cần tăng đúng 0.1% (1 đơn vị tenths) là lưu và hiện New Best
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
            std::string decText = formatTenths(m_fields->m_newBestTenths);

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

// Hàm quét đệ quy đổi các nhãn "X%" khớp với kỷ lục gốc thành "X.Y%"
void replacePercentLabels(CCNode* root, GJGameLevel* level) {
    if (!root || !level) return;
    int bestTenths = getBestTenths(level);
    if (bestTenths <= 0) return;

    std::string formatted = formatTenths(bestTenths);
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
class $modify(DecimalLevelInfoLayer, LevelInfoLayer) {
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
class $modify(DecimalEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        replacePercentLabels(this, m_level);
        return true;
    }
};

// 4. Danh sách tìm kiếm Level (LevelCell)
class $modify(DecimalLevelCell, LevelCell) {
    void loadCustomLevelCell() {
        LevelCell::loadCustomLevelCell();
        replacePercentLabels(m_mainLayer, m_level);
    }
};

// 5. Màn hình Pause trong lúc chơi
class $modify(DecimalPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (auto* pl = PlayLayer::get()) {
            replacePercentLabels(this, pl->m_level);
        }
    }
};
