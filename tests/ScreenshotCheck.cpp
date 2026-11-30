// ---------------------------------------------------------------------------
// Verifies an engine screenshot shows the rendered demo scene.
//
// The engine smoke test proves NexusEngine starts, runs and shuts down. On its
// own it cannot tell a working renderer from one that clears the screen and
// draws nothing, since both exit 0. This looks for the demo's floor: a field
// of lit orange that only the 3D pass produces - neither the clear colour nor
// the UI is anywhere near it.
//
// Usage: NexusScreenshotCheck <image.png>
// ---------------------------------------------------------------------------

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wunused-function"
    #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
    #pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "stb_image.h"
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

#include <cstdio>

namespace {

/// The floor's base colour is (0.8, 0.4, 0.2); lit, it lands around
/// (135, 67, 34). This accepts that hue across a wide brightness range, so
/// lighting tweaks do not break the check, while rejecting greys, blues and
/// the dark clear colour.
bool IsFloorColour(const unsigned char* p) {
    const int r = p[0];
    const int g = p[1];
    const int b = p[2];
    return r > 60 && r > g + g / 2 && r > b * 2 + 10 && g > b;
}

/// The floor covers roughly a quarter of the default view. Requiring 5%
/// leaves room for UI panels over it without accepting an empty frame.
constexpr double kMinimumFloorFraction = 0.05;

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <image.png>\n", argv[0]);
        return 2;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load(argv[1], &width, &height, &channels, 4);
    if (pixels == nullptr) {
        std::fprintf(stderr, "FAIL: cannot load %s: %s\n", argv[1], stbi_failure_reason());
        return 1;
    }

    long long floorPixels = 0;
    const long long total = static_cast<long long>(width) * height;
    for (long long i = 0; i < total; ++i) {
        if (IsFloorColour(pixels + i * 4)) {
            ++floorPixels;
        }
    }
    stbi_image_free(pixels);

    const double fraction = total > 0 ? static_cast<double>(floorPixels) / static_cast<double>(total) : 0.0;
    std::printf("%s: %dx%d, %.1f%% floor-coloured pixels (need %.1f%%)\n",
                argv[1], width, height, fraction * 100.0, kMinimumFloorFraction * 100.0);

    if (fraction < kMinimumFloorFraction) {
        std::fprintf(stderr, "FAIL: the demo scene does not appear to have been rendered\n");
        return 1;
    }

    std::printf("PASSED\n");
    return 0;
}
