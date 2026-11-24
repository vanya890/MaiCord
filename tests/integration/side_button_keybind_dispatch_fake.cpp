#include "shell/shortcuts.hpp"

// Windows app-core test twins omit the client-only custom-keybind input unit.
// This fake satisfies button_input.cpp while keeping side buttons unbound in
// test fixtures that do not exercise the client shortcut dispatcher.
namespace maicord::app_detail {
bool application_custom_keybind_input(UiInputKind, u32, bool) noexcept {
    return false;
}
} // namespace maicord::app_detail
