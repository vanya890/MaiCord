#include "shell/shortcuts.hpp"

// The UI probe links button_input.cpp without the custom-keybind input unit.
// This fake replaces src/app/shell/custom_keybind_input.cpp at link time and
// leaves side buttons unbound in the pointer-routing probe.
namespace maicord::app_detail {
bool application_custom_keybind_input(UiInputKind, u32, bool) noexcept {
    return false;
}
} // namespace maicord::app_detail
