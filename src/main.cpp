#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/file.hpp>
#include "replay.hpp"
#include <Geode/modify/PauseLayer.hpp>
using namespace geode::prelude;

static std::vector<Input> s_inputs;
static size_t s_next = 0;
static bool s_active = false;
static bool s_sending = false;

static void showText(GJBaseGameLayer* layer, std::string const& text) {
    auto label = static_cast<CCLabelBMFont*>(layer->getChildByID("jitter-label"_spr));
    if (!label) {
        label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setID("jitter-label"_spr);
        label->setAnchorPoint({0.f, 0.f});
        label->setPosition({5.f, 40.f});
        label->setScale(0.5f);
        layer->addChild(label, 10000);
    }
    label->setString(text.c_str());
        label->setVisible(Mod::get()->getSettingValue<bool>("show-text"));
}

static void load() {
    s_active = false;
    s_next = 0;
    if (!Mod::get()->getSettingValue<bool>("enabled")) return;
    auto path = std::static_pointer_cast<FileSettingV3>(Mod::get()->getSetting("replay"))->getValue();
    std::vector<uint8_t> bytes = geode::utils::file::readBinary(path).unwrapOr(std::vector<uint8_t>{});
    std::vector<Input> recorded;
    if (!decode(bytes, recorded)) {
        return;
    }
    for (auto& in : recorded) in.orig = in.frame;
    static std::mt19937 rng{std::random_device{}()};
    int max = static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-offset"));
    bool zero = Mod::get()->getSettingValue<bool>("allow-zero");
    s_inputs = max ? jitter(recorded, max, rng, zero) : recorded;
    s_active = true;
}

class $modify(PlayLayer) {
    void resetLevel() {
        s_active = false;
        PlayLayer::resetLevel();
        if (!m_isPracticeMode) load();
        auto status = s_active
            ? fmt::format("Jitter ON: {} inputs, max {}", s_inputs.size(), Mod::get()->getSettingValue<int64_t>("max-offset"))
            : std::string("Jitter OFF");
        showText(this, status);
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
                if (in.down) showText(this, fmt::format("Click at {}: planned {:+}, sent {:+}", in.orig, in.frame - in.orig, now - in.orig));
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
    void handleButton(bool down, int button, bool isPlayer1) {
        if (s_active && !s_sending && PlayLayer::get() == static_cast<GJBaseGameLayer*>(this)) return;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

$on_game(Loaded) {
    listenForKeybindSettingPresses("open-menu", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        if (auto play = PlayLayer::get(); play && !play->m_isPaused) play->pauseGame(false);
        openSettingsPopup(Mod::get());
    });
    listenForKeybindSettingPresses("toggle", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        bool on = !Mod::get()->getSettingValue<bool>("enabled");
        Mod::get()->setSettingValue<bool>("enabled", on);
        if (!on && s_active) {
            s_active = false;
            if (auto play = PlayLayer::get()) {  // let go of anything the macro was holding
                play->handleButton(false, 1, true);
                play->handleButton(false, 1, false);
            }
        }
    });
} 
class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (!Mod::get()->getSettingValue<bool>("hide-silicate")) return;
        // wait a moment so Silicate has added its button first
        queueInMainThread([self = Ref(this)] {
            if (auto button = self->getChildByIDRecursive("peony.silicate/silicate-button")) {
                button->setVisible(false);
            }
        });
    }
};
