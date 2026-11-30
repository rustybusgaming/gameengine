// ---------------------------------------------------------------------------
// MotionControlSystem: stand-in for platforms without its backend
// (non-Windows).
//
// Motion control is built on the Kinect SDK and XInput, both Windows-only.
// This reports it unavailable; Engine already treats motion control as
// optional. Only the lifecycle is defined, so any other use off Windows is a
// link error rather than a tracker that never reports anything.
// ---------------------------------------------------------------------------

#include "MotionControlSystem.h"
#include "Logger.h"
#include "Platform.h"

namespace Nexus {

MotionControlSystem::MotionControlSystem() = default;

MotionControlSystem::~MotionControlSystem() {
    Shutdown();
}

bool MotionControlSystem::Initialize() {
    Logger::Info("Motion control is not available on " + Platform::GetPlatformName() +
                 ": it needs the Kinect SDK and XInput, which are Windows-only");
    return false;
}

void MotionControlSystem::Shutdown() {
}

void MotionControlSystem::Update(float deltaTime) {
    (void)deltaTime;
}

} // namespace Nexus
