// ---------------------------------------------------------------------------
// InputManager: SDL2 backend (non-Windows).
//
// Fills the same state arrays as the Win32 backend - keyboard bytes indexed
// by the DirectInput scancodes KeyCode is defined in, 0x80 meaning "down" -
// so the queries in InputManager_Common.cpp behave identically. SDL's
// keyboard and mouse state are polled; the wheel, which SDL reports only as
// events, comes from the platform layer's event pump.
// ---------------------------------------------------------------------------

#include "InputManager.h"
#include "Logger.h"
#include "Platform.h"

#include <SDL.h>

#include <cstring>
#include <utility>

namespace Nexus {

namespace {

/// KeyCode values are DirectInput scancodes; SDL has its own numbering.
/// Every KeyCode the engine defines is listed here.
constexpr std::pair<KeyCode, SDL_Scancode> kKeyMap[] = {
    {KeyCode::A, SDL_SCANCODE_A}, {KeyCode::B, SDL_SCANCODE_B}, {KeyCode::C, SDL_SCANCODE_C},
    {KeyCode::D, SDL_SCANCODE_D}, {KeyCode::E, SDL_SCANCODE_E}, {KeyCode::F, SDL_SCANCODE_F},
    {KeyCode::G, SDL_SCANCODE_G}, {KeyCode::H, SDL_SCANCODE_H}, {KeyCode::I, SDL_SCANCODE_I},
    {KeyCode::J, SDL_SCANCODE_J}, {KeyCode::K, SDL_SCANCODE_K}, {KeyCode::L, SDL_SCANCODE_L},
    {KeyCode::M, SDL_SCANCODE_M}, {KeyCode::N, SDL_SCANCODE_N}, {KeyCode::O, SDL_SCANCODE_O},
    {KeyCode::P, SDL_SCANCODE_P}, {KeyCode::Q, SDL_SCANCODE_Q}, {KeyCode::R, SDL_SCANCODE_R},
    {KeyCode::S, SDL_SCANCODE_S}, {KeyCode::T, SDL_SCANCODE_T}, {KeyCode::U, SDL_SCANCODE_U},
    {KeyCode::V, SDL_SCANCODE_V}, {KeyCode::W, SDL_SCANCODE_W}, {KeyCode::X, SDL_SCANCODE_X},
    {KeyCode::Y, SDL_SCANCODE_Y}, {KeyCode::Z, SDL_SCANCODE_Z},
    {KeyCode::Space, SDL_SCANCODE_SPACE},
    {KeyCode::Enter, SDL_SCANCODE_RETURN},
    {KeyCode::Escape, SDL_SCANCODE_ESCAPE},
    {KeyCode::Left, SDL_SCANCODE_LEFT},
    {KeyCode::Right, SDL_SCANCODE_RIGHT},
    {KeyCode::Up, SDL_SCANCODE_UP},
    {KeyCode::Down, SDL_SCANCODE_DOWN},
};

/// What DirectInput reports per wheel notch, so GetMouseWheelDelta means the
/// same thing on both backends.
constexpr int kWheelDeltaPerNotch = 120;

} // namespace

InputManager::InputManager()
    : hwnd_(nullptr)
    , directInput_(nullptr)
    , keyboard_(nullptr)
    , mouse_(nullptr)
    , mouseX_(0)
    , mouseY_(0)
    , prevMouseX_(0)
    , prevMouseY_(0)
    , initialized_(false)
{
    std::memset(&keyboardState_, 0, sizeof(keyboardState_));
    std::memset(&prevKeyboardState_, 0, sizeof(prevKeyboardState_));
    std::memset(&mouseState_, 0, sizeof(mouseState_));
    std::memset(&prevMouseState_, 0, sizeof(prevMouseState_));
}

InputManager::~InputManager() {
    Shutdown();
}

bool InputManager::Initialize(HWND hwnd) {
    if (initialized_) return true;

    hwnd_ = hwnd;

    // Controllers are a separate SDL subsystem from the video one the window
    // brought up. Without it the engine still has keyboard and mouse, so a
    // failure here is not fatal.
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        Logger::Warning("Game controller support unavailable: " + std::string(SDL_GetError()));
    }

    initialized_ = true;
    Logger::Info("Input manager initialized (SDL2)");
    return true;
}

void InputManager::Shutdown() {
    if (!initialized_) return;

    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) != 0) {
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    }

    hwnd_ = nullptr;
    initialized_ = false;
}

void InputManager::Update() {
    if (!initialized_) return;

    UpdateKeyboard();
    UpdateMouse();
    UpdateControllers();
}

void InputManager::UpdateKeyboard() {
    prevKeyboardState_ = keyboardState_;

    // Valid for the life of the application; refreshed by SDL's event pump,
    // which Platform::ProcessMessages runs before Engine updates input.
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    for (const auto& [key, scancode] : kKeyMap) {
        keyboardState_[static_cast<size_t>(key)] = state[scancode] ? 0x80 : 0x00;
    }
}

void InputManager::UpdateMouse() {
    prevMouseState_ = mouseState_;
    prevMouseX_ = mouseX_;
    prevMouseY_ = mouseY_;

    const Uint32 buttons = SDL_GetMouseState(&mouseX_, &mouseY_);
    mouseState_.rgbButtons[static_cast<int>(MouseButton::Left)]   = (buttons & SDL_BUTTON_LMASK) ? 0x80 : 0x00;
    mouseState_.rgbButtons[static_cast<int>(MouseButton::Right)]  = (buttons & SDL_BUTTON_RMASK) ? 0x80 : 0x00;
    mouseState_.rgbButtons[static_cast<int>(MouseButton::Middle)] = (buttons & SDL_BUTTON_MMASK) ? 0x80 : 0x00;

    mouseState_.lX = mouseX_ - prevMouseX_;
    mouseState_.lY = mouseY_ - prevMouseY_;
    mouseState_.lZ = Platform::GetMouseWheelDeltaThisFrame() * kWheelDeltaPerNotch;
}

void InputManager::UpdateControllers() {
    // SDL tracks hot-plugging itself; the queries below read it directly.
}

int InputManager::GetMouseWheelDelta() const {
    return static_cast<int>(mouseState_.lZ);
}

int InputManager::GetConnectedControllerCount() const {
    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0) return 0;

    int count = 0;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            ++count;
        }
    }
    return count;
}

bool InputManager::IsControllerConnected(int controllerId) const {
    if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0) return false;
    return controllerId >= 0 && controllerId < SDL_NumJoysticks() && SDL_IsGameController(controllerId);
}

} // namespace Nexus
