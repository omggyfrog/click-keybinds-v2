// Click Keybinds
//
// Lets you pick the keys that click for Player 1 and Player 2, with separate keys for
// playing a level and for the editor playtest. Ctrl (either side, alone or in a combo) is a
// valid key.
//
// How it works: the four keybind settings in mod.json hold the keys. Instead of relying on
// Geode's own keybind dispatcher (which is only switched on at startup if some keybind is
// already set), this mod listens to raw keyboard input itself, so changing a key in the
// settings takes effect immediately. When a bound key goes down in the right place, it
// sends the same "Player 1 Jump" / "Player 2 Jump" action to the game's UILayer that the
// game's own keybinds send, and the key press is swallowed so it isn't handled twice.
// Everything else (editor shortcuts, menus, text fields, a paused game) is left alone.

#include <Geode/Geode.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/cocos/text_input_node/CCIMEDispatcher.h>
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/UILayer.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    enum class Context { InGame, Editor };
    enum class Player { P1, P2 };

    struct Binding {
        char const* settingKey; // key in mod.json
        Context context;        // where the binding is active
        Player player;          // who it clicks for
    };

    constexpr std::array<Binding, 4> BINDINGS {{
        { "p1-click-ingame", Context::InGame, Player::P1 },
        { "p2-click-ingame", Context::InGame, Player::P2 },
        { "p1-click-editor", Context::Editor, Player::P1 },
        { "p2-click-editor", Context::Editor, Player::P2 },
    }};

    // For each binding: the keys whose press we swallowed and still owe a release for.
    // The click is held down while this is non-empty, so a binding with several keys
    // stays down until the last one is let go.
    std::array<std::vector<enumKeyCodes>, BINDINGS.size()> s_held;

    // ---- where are we? ---------------------------------------------------------------

    struct Active {
        Context context;
        UILayer* ui;
    };

    // The UILayer to click on, and which set of bindings applies, or nothing if the player
    // isn't in a running level / editor playtest right now.
    std::optional<Active> findActive() {
        if (auto* playLayer = PlayLayer::get()) {
            if (playLayer->m_isPaused || playLayer->m_hasCompletedLevel || !playLayer->m_uiLayer) {
                return std::nullopt;
            }
            return Active { Context::InGame, playLayer->m_uiLayer };
        }
        if (auto* editor = LevelEditorLayer::get()) {
            if (editor->m_playbackMode == PlaybackMode::Playing && editor->m_uiLayer) {
                return Active { Context::Editor, editor->m_uiLayer };
            }
        }
        return std::nullopt;
    }

    // ---- matching keys ---------------------------------------------------------------

    // The modifier a modifier key sets on itself (Ctrl -> Control, ...), or None.
    // Platforms report a modifier key's own press with that modifier already set, and
    // Geode's key recorder stores it that way, so we have to look past it when matching.
    std::uint8_t selfModifier(enumKeyCodes key) {
        switch (key) {
            case KEY_Control:
            case KEY_LeftControl:
            case KEY_RightControl:
                return KeyboardModifier::Control;
            case KEY_Shift:
            case KEY_LeftShift:
            case KEY_RightShift:
                return KeyboardModifier::Shift;
            case KEY_Alt:
            case KEY_LeftMenu:
            case KEY_RightMenu:
                return KeyboardModifier::Alt;
            case KEY_LeftWindowsKey:
            case KEY_RightWindowsKey:
                return KeyboardModifier::Super;
            default:
                return KeyboardModifier::None;
        }
    }

    // Is `pressed` the key `bound` asks for? A generic Ctrl / Shift / Alt binding accepts
    // either physical key.
    bool sameKey(enumKeyCodes bound, enumKeyCodes pressed) {
        if (bound == pressed) {
            return true;
        }
        switch (bound) {
            case KEY_Control: return pressed == KEY_LeftControl || pressed == KEY_RightControl;
            case KEY_Shift:   return pressed == KEY_LeftShift   || pressed == KEY_RightShift;
            case KEY_Alt:     return pressed == KEY_LeftMenu    || pressed == KEY_RightMenu;
            default:          return false;
        }
    }

    // The modifiers a binding needs held on top of its own key.
    std::uint8_t requiredModifiers(Keybind const& bound) {
        return static_cast<std::uint8_t>(bound.modifiers.value & ~selfModifier(bound.key));
    }

    // Same rule as Geode's own keybinds: the key has to be the right one, and every
    // modifier in the binding has to be held (extra modifiers being held is fine).
    bool matches(Keybind const& bound, enumKeyCodes key, KeyboardModifier held) {
        if (!sameKey(bound.key, key)) {
            return false;
        }
        return (requiredModifiers(bound) & ~static_cast<int>(held.value)) == 0;
    }

    // How specifically binding `index` matches this key press: the number of extra
    // modifiers in its best-matching key, or -1 if none of its keys match.
    int matchScore(std::size_t index, enumKeyCodes key, KeyboardModifier held) {
        int best = -1;
        auto keybinds = Mod::get()->getSettingValue<std::vector<Keybind>>(BINDINGS[index].settingKey);
        for (auto const& keybind : keybinds) {
            if (matches(keybind, key, held)) {
                best = std::max(best, std::popcount(requiredModifiers(keybind)));
            }
        }
        return best;
    }

    // ---- sending clicks --------------------------------------------------------------

    void sendClick(UILayer* ui, Player player, bool down, double timestamp) {
        auto action = player == Player::P1 ? GJActionID::Player1Jump : GJActionID::Player2Jump;
        bool handled = ui->handleAction(static_cast<int>(action), down, timestamp);
        bool usedQueue = false;
        if (!handled) {
            // The game didn't take the action, so push the button straight into its input queue.
            if (auto* layer = GJBaseGameLayer::get()) {
                layer->queueButton(static_cast<int>(PlayerButton::Jump), down, player == Player::P2, timestamp);
                usedQueue = true;
            }
        }
        log::info("{} click {} (game action {}{})",
            player == Player::P1 ? "P1" : "P2", down ? "down" : "up",
            handled ? "accepted" : "refused", usedQueue ? ", used the button queue instead" : "");
    }

    // The keys currently set for binding `index`, as text, for the log.
    std::string describeKeys(std::size_t index) {
        std::string out;
        for (auto const& keybind : Mod::get()->getSettingValue<std::vector<Keybind>>(BINDINGS[index].settingKey)) {
            if (!out.empty()) {
                out += ", ";
            }
            out += keybind.toString();
        }
        return out.empty() ? "(none)" : out;
    }

    // ---- key events ------------------------------------------------------------------

    bool isHeld(enumKeyCodes key) {
        for (auto const& held : s_held) {
            if (std::find(held.begin(), held.end(), key) != held.end()) {
                return true;
            }
        }
        return false;
    }

    // Forget `key` everywhere, and let go of the click for any binding left with no keys down.
    // Returns whether the key was one we had swallowed the press of.
    bool releaseKey(enumKeyCodes key, double timestamp) {
        bool wasHeld = false;
        for (std::size_t i = 0; i < BINDINGS.size(); i++) {
            auto& held = s_held[i];
            auto it = std::find(held.begin(), held.end(), key);
            if (it == held.end()) {
                continue;
            }
            wasHeld = true;
            held.erase(it);
            if (held.empty()) {
                // Use whatever game layer exists now: the level may have been left or
                // restarted since the key went down, and that's fine.
                if (auto* ui = UILayer::get()) {
                    sendClick(ui, BINDINGS[i].player, false, timestamp);
                }
            }
        }
        return wasHeld;
    }

    bool pressKey(KeyboardInputData& data) {
        // A press for a key we still think is down means we missed its release (for
        // example after alt-tabbing), so settle that first.
        releaseKey(data.key, data.timestamp);

        // Typing into a text field: hands off, like the game's own keybinds.
        if (CCIMEDispatcher::sharedDispatcher()->hasDelegate()) {
            return false;
        }

        auto active = findActive();

        // Diagnostics: say what we saw. Only while playing, or for Ctrl/Shift/Alt anywhere
        // (never while typing in a text field, see above).
        if (active || selfModifier(data.key) != KeyboardModifier::None) {
            log::info("key down: code {} modifiers {} -> {}", static_cast<int>(data.key),
                static_cast<int>(data.modifiers.value),
                !active ? "ignored (not in a running level or editor playtest)" :
                active->context == Context::InGame ? "in a level" : "in an editor playtest");
        }
        if (!active) {
            return false;
        }

        // Of the bindings that apply here, the ones that match most specifically win.
        // So P1 = Space and P2 = Ctrl+Space work side by side, while a key given to both
        // players clicks for both.
        std::array<int, BINDINGS.size()> scores;
        scores.fill(-1);
        int best = -1;
        for (std::size_t i = 0; i < BINDINGS.size(); i++) {
            if (BINDINGS[i].context != active->context) {
                continue;
            }
            scores[i] = matchScore(i, data.key, data.modifiers);
            best = std::max(best, scores[i]);
        }
        if (best < 0) {
            log::info("  no binding matched. Keys set here: P1 [{}], P2 [{}]",
                describeKeys(active->context == Context::InGame ? 0 : 2),
                describeKeys(active->context == Context::InGame ? 1 : 3));
            return false;
        }

        for (std::size_t i = 0; i < BINDINGS.size(); i++) {
            if (scores[i] != best) {
                continue;
            }
            bool wasIdle = s_held[i].empty();
            s_held[i].push_back(data.key);
            if (wasIdle) {
                sendClick(active->ui, BINDINGS[i].player, true, data.timestamp);
            }
        }
        return true; // swallow it so the game doesn't also act on this key
    }

    // Returns true to swallow the key event, false to let it carry on as normal.
    bool handleKeyboardInput(KeyboardInputData& data) {
        if (data.key == KEY_None || data.key == KEY_Unknown) {
            return false;
        }
        switch (data.action) {
            case KeyboardInputData::Action::Press:
                return pressKey(data);
            case KeyboardInputData::Action::Repeat:
                // Key repeat for a key we swallowed the press of.
                return isHeld(data.key);
            case KeyboardInputData::Action::Release: {
                // We swallowed the press, so swallow the release as well...
                bool wasHeld = releaseKey(data.key, data.timestamp);
                // ...except for Ctrl / Shift / Alt. The game works out which of those are held
                // from the key events it is shown, and it never saw this one go down. Letting it
                // see the release makes sure it can't be left thinking Ctrl is stuck down.
                return wasHeld && selfModifier(data.key) == KeyboardModifier::None;
            }
        }
        return false;
    }
}

$on_mod(Loaded) {
    KeyboardInputEvent().listen([](KeyboardInputData& data) -> bool {
        return handleKeyboardInput(data);
    }).leak();
    log::info("Click Keybinds is active");
    for (std::size_t i = 0; i < BINDINGS.size(); i++) {
        log::info("  {}: {}", BINDINGS[i].settingKey, describeKeys(i));
    }
}
