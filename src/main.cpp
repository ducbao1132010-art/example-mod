#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <cmath>

using namespace geode::prelude;

// Key lưu trữ theo từng level
std::string getLevelSaveKey(GJGameLevel* level) {
    if (!level) return "";
    if (level->m_levelID.value() > 0) {
        return fmt::format("dec-best-id-{}", level->m_levelID.value());
    }
    return fmt::format("dec-best-local-{}-{}", level->m_levelName, level->m_levelRev);
}

// Lấy kỷ lục thập phân (tính theo đơn vị 0.1% dưới dạng số nguyên để không bao giờ sai số)
int getBestTenths(GJGameLevel* level) {
    if (!level) return 0;
    int vanillaTenths = level->m_normalPercent.value() * 10;
    std::string key = getLevelSaveKey(level);
    if (key.empty()) return vanillaTenths;

    int savedTenths = Mod::get()->getSavedValue<int>(key, 0);
    return std::max(vanillaTenths, savedTenths);
}

// Cập nhật duy nhất con số nằm bên trong thanh bar ngoài menu
void applyDecimalToMenuLabel(CCLayer* layer, GJGameLevel* level) {
    if (!layer || !level) return;
    int bestTenths = getBestTenths(level);
    if (bestTenths <= 0) return;

    std::string formatted = (bestTenths >= 1000)
        ? "100%"
        : fmt::format("{:.1f}%", bestTenths / 10.0f);

    // Khóa chữ phía trên thanh bar luôn là "Normal Mode"
    if (auto* titleLabel = typeinfo_cast<CCLabelBMFont*>(layer->getChildByIDRecursive("normal-mode-label"))) {
        titleLabel->setString("Normal Mode");
    }

    // Đổi con số bên trong thanh bar thành số thập phân
    if (auto* progressLabel = typeinfo_cast<CCLabelBMFont*>(layer->getChildByIDRecursive("normal-progress-label"))) {
        progressLabel->setString(formatted.c_str());
    }
}

// 1. Xử lý trong màn chơi: Tăng đúng 0.1% là hiện New Best
class $modify(DecimalPlayLayer, PlayLayer) {
    struct Fields {
        int m_newBestTenths = 0;
    };

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // Lấy phần trăm thực tế NGAY LÚC CHẾT (trước khi hàm gốc xử lý)
        float rawPercent = this->getCurrentPercent();
        if (rawPercent < 0.0f) rawPercent = 0.0f;
        if (rawPercent > 100.0f) rawPercent = 100.0f;

        // Cắt về 1 chữ số thập phân (cộng 0.0005f để tránh lỗi 12.9 -> 12.8999)
        int currentTenths = static_cast<int>(std::floor(rawPercent * 10.0f + 0.0005f));

        int oldVanillaInt = m_level ? m_level->m_normalPercent.value() : 0;
        int oldBestTenths = getBestTenths(m_level);

        // Chạy logic chết mặc định của game
        PlayLayer::destroyPlayer(player, object);

        // Bỏ qua nếu đang chơi Practice hoặc StartPos (TestMode)
        if (!m_level || m_isPracticeMode || m_isTestMode) return;

        // Chỉ cần hơn kỷ lục cũ đúng 1 đơn vị phần mười (= 0.1%) là tính New Best!
        if (currentTenths > oldBestTenths) {
            std::string key = getLevelSaveKey(m_level);
            if (!key.empty()) {
                Mod::get()->setSavedValue<int>(key, currentTenths);
            }
            m_fields->m_newBestTenths = currentTenths;

            int newVanillaInt = m_level->m_normalPercent.value();
            // Nếu phần nguyên không tăng (ví dụ 12.8% -> 12.9%), game gốc không tự hiện New Best
            // Ta chủ động gọi bảng New Best của game
            if (newVanillaInt == oldVanillaInt && currentTenths < 1000) {
                this->showNewBest(true, 0, 0, false, false, false);
            }
        }
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);

        // Đổi con số trên bảng thông báo New Best thành dạng thập phân (vd: 12.9%)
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
