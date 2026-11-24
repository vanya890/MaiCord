#include "shortcuts.hpp"
#include "state.hpp"
#include "../settings/keybinds_settings.hpp"
#include "../plugins/plugins.hpp"
#include "../voice/settings.hpp"

namespace maicord::app_detail {

bool application_custom_keybind_input(UiInputKind kind, u32 code, bool repeated) noexcept {
    if ((kind != UiInputKind::key_down && kind != UiInputKind::system_key_down) || !g_app.account_ui ||
        g_app.login.visible || shortcut_key_is_modifier(code) || application_keybinds_settings_recording() ||
        application_voice_settings_recording())
        return false;
    const auto& custom = application_custom_keybinds();
    const u32 index = custom.count ? custom_keybinds_find(custom, shortcut_chord_from_keyboard(code))
                                   : kCustomKeybindMaximum;
    // Plugin chords never match a custom keybind; they apply only outside overlays.
    if (index >= kCustomKeybindMaximum)
        return application_plugins_keybind_input(kind, code, repeated);
    if (!repeated)
        application_custom_keybind_action(custom.items[index].action);
    return true;
}

} // namespace maicord::app_detail
