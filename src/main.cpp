#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/file.hpp>
#include "replay.hpp"
using namespace geode::prelude;

static std::vector<Input> s_inputs;
static size_t s_next = 0;
static bool s_active = false;
static bool s_sending = false;

static void load() {
    s_active = false;
    s_next = 0;
    if (!Mod::get()->getSettingValue<bool>("enabled")) return;
    std::vector<uint8_t> bytes = geode::utils::file::readBinary(Mod::get()->getSaveDir() / "replay.slc").unwrapOr(std::vector<uint8_t>{});
    std::vector<Input> recorded;
    if (!decode(bytes, recorded)) {
        Notification::create("SLC Jitter: cannot read replay.slc", NotificationIcon::Error)->show();
        return;
    }
    static std::mt19937 rng{std::random_device{}()};
       int max = static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-offset"));
    s_inputs = max ? jitter(recorded, max, rng) : recorded;
    s_active = true;
}

class $modify(PlayLayer) {
    void resetLevel() {
        s_active = false;
        PlayLayer::resetLevel();
        if (!m_isPracticeMode) load();
    }
    void onQuit() {
        s_active = false;
        PlayLayer::onQuit();
    }
};

class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (s_active && !isHalfTick && PlayLayer::get() == static_cast<GJBaseGameLayer*>(this)) {
                       auto now = m_gameState.m_currentProgress / 2 + Mod::get()->getSettingValue<int64_t>("timing-fix");
            while (s_next < s_inputs.size() && s_inputs[s_next].frame <= now) {
                auto const& in = s_inputs[s_next++];
                s_sending = true;
                this->handleButton(in.down, in.button, !in.p2);
                s_sending = false;
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
    void handleButton(bool down, int button, bool isPlayer1) {
        if (s_active && !s_sending && PlayLayer::get() == static_cast<GJBaseGameLayer*>(this)) return;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};
