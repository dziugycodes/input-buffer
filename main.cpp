#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

// How it works: the game already jumps on the first possible tick while you
// HOLD the button. So if you let go too early, this keeps the button held
// until you jump, or until the buffer runs out.
namespace {
    constexpr int JUMP = 1;

    struct Buffer {
        bool active = false;   // a click is being tracked
        bool waiting = false;  // you let go, but we're still holding it
        bool acted = false;    // the click has done something
        int ticks = 0;         // ticks since the click
        int heldFor = 0;       // how long you really held it
        int actedAt = 0;
    };
    Buffer s_buffers[2];       // player 1, player 2

    int bufferTicks() {
        return static_cast<int>(Mod::get()->getSettingValue<int64_t>("buffer-ticks"));
    }

    // Ship, UFO, wave and swing are left alone
    bool canBuffer(PlayerObject* p) {
        return p && !p->m_isShip && !p->m_isBird && !p->m_isDart && !p->m_isSwing;
    }
}

class $modify(BufferLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (button != JUMP || !PlayLayer::get()) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
        auto& b = s_buffers[isPlayer1 ? 0 : 1];
        auto player = isPlayer1 ? m_player1 : m_player2;

        if (down) {
            // clicked again while we were still holding: let go first
            if (b.waiting) GJBaseGameLayer::handleButton(false, button, isPlayer1);
            b = Buffer{};
            b.active = true;
        } else {
            if (b.active && !b.acted && canBuffer(player) && b.ticks < bufferTicks()) {
                b.waiting = true;
                b.heldFor = b.ticks;
                return; // swallow the release for now
            }
            b = Buffer{};
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    // Runs once per physics tick
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (PlayLayer::get() && !isHalfTick) {
            for (int i = 0; i < 2; i++) {
                auto& b = s_buffers[i];
                if (!b.active) continue;
                b.ticks++;
                if (!b.waiting) continue;

                auto player = i == 0 ? m_player1 : m_player2;
                // the robot keeps your original hold length, so jump height is right
                int extra = player && player->m_isRobot ? b.heldFor : 0;
                bool done = b.acted
                    ? b.ticks > b.actedAt + extra
                    : b.ticks > bufferTicks() || !canBuffer(player);

                if (done) {
                    b = Buffer{};
                    GJBaseGameLayer::handleButton(false, JUMP, i == 0);
                }
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

// Called whenever a player jumps, flips or uses an orb
class $modify(BufferPlayer, PlayerObject) {
    void incrementJumps() {
        PlayerObject::incrementJumps();
        auto layer = PlayLayer::get();
        if (!layer) return;

        int slot = -1;
        if (this == layer->m_player1) slot = 0;
        else if (this == layer->m_player2) slot = s_buffers[1].active ? 1 : 0;
        if (slot < 0) return;

        auto& b = s_buffers[slot];
        if (b.active && !b.acted) {
            b.acted = true;
            b.actedAt = b.ticks;
        }
    }
};

class $modify(BufferPlayLayer, PlayLayer) {
    void resetLevel() {
        for (int i = 0; i < 2; i++) {
            bool waiting = s_buffers[i].waiting;
            s_buffers[i] = Buffer{}; // clear first, so the release goes through
            if (waiting) GJBaseGameLayer::handleButton(false, JUMP, i == 0);
        }
        PlayLayer::resetLevel();
    }
};
