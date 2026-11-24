#include "shortcuts.hpp"

// The UI probe links button_input.cpp without the full shortcut runtime. The
// production client supplies this symbol from shortcuts.cpp; this inert fake
// keeps the probe focused on pointer routing and leaves side buttons unbound.
namespace maicord::app_detail {
bool application_custom_keybind_input(UiInputKind, u32, bool) noexcept {
    return false;
}
} // namespace maicord::app_detail
