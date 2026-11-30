// ---------------------------------------------------------------------------
// InputManager: state queries shared by every backend.
//
// Each backend's Update() fills the same arrays - keyboardState_ indexed by
// the DirectInput scancodes KeyCode is defined in, and mouseState_'s button
// bytes - with 0x80 meaning "down". Everything here only reads them, so it is
// the same code on every platform.
// ---------------------------------------------------------------------------

#include "InputManager.h"

namespace Nexus {

bool InputManager::IsKeyDown(KeyCode key) const {
    if (!initialized_) return false;
    return (keyboardState_[static_cast<int>(key)] & 0x80) != 0;
}

bool InputManager::IsKeyPressed(KeyCode key) const {
    if (!initialized_) return false;
    int keyIndex = static_cast<int>(key);
    return (keyboardState_[keyIndex] & 0x80) && !(prevKeyboardState_[keyIndex] & 0x80);
}

bool InputManager::IsKeyReleased(KeyCode key) const {
    if (!initialized_) return false;
    int keyIndex = static_cast<int>(key);
    return !(keyboardState_[keyIndex] & 0x80) && (prevKeyboardState_[keyIndex] & 0x80);
}

bool InputManager::IsMouseButtonDown(MouseButton button) const {
    if (!initialized_) return false;
    return (mouseState_.rgbButtons[static_cast<int>(button)] & 0x80) != 0;
}

bool InputManager::IsMouseButtonPressed(MouseButton button) const {
    if (!initialized_) return false;
    int buttonIndex = static_cast<int>(button);
    return (mouseState_.rgbButtons[buttonIndex] & 0x80) && 
           !(prevMouseState_.rgbButtons[buttonIndex] & 0x80);
}

bool InputManager::IsMouseButtonReleased(MouseButton button) const {
    if (!initialized_) return false;
    int buttonIndex = static_cast<int>(button);
    return !(mouseState_.rgbButtons[buttonIndex] & 0x80) && 
           (prevMouseState_.rgbButtons[buttonIndex] & 0x80);
}

void InputManager::GetMousePosition(int& x, int& y) const {
    x = mouseX_;
    y = mouseY_;
}

void InputManager::GetMouseDelta(int& deltaX, int& deltaY) const {
    deltaX = mouseX_ - prevMouseX_;
    deltaY = mouseY_ - prevMouseY_;
}

} // namespace Nexus
