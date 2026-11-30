# ---------------------------------------------------------------------------
# Nexus Engine test suite
#
# Tests link only against the portable core, so they build and run on every
# platform - which is the point: they are what stops the cross-platform build
# from silently rotting again.
# ---------------------------------------------------------------------------

set(NEXUS_TEST_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_BINARY_DIR}/include
    ${NEXUS_THIRD_PARTY_INCLUDE_DIRS}
)

# Registers one test executable and its CTest entry.
function(nexus_add_test test_name)
    add_executable(${test_name} ${ARGN})

    target_include_directories(${test_name} PRIVATE ${NEXUS_TEST_INCLUDE_DIRS})

    set_target_properties(${test_name} PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tests
    )

    if(MSVC)
        target_compile_options(${test_name} PRIVATE /W4)
    else()
        target_compile_options(${test_name} PRIVATE -Wall -Wextra)
    endif()

    add_test(NAME ${test_name} COMMAND ${test_name})

    # A test that crashes or hangs should fail the run, not stall CI.
    set_tests_properties(${test_name} PROPERTIES TIMEOUT 120)
endfunction()

# The math tests exercise compat/win32/DirectXMath.h only, so they deliberately
# do not link the engine - on Windows this compiles against the real SDK header
# and becomes a conformance check of the portable version against the original.
nexus_add_test(NexusMathTests MathTests.cpp)

# Parser tests cover the header-only Valve block extractor.
nexus_add_test(NexusParserTests ParserTests.cpp)

# Core tests need the platform layer and timer implementations.
nexus_add_test(NexusCoreTests
    CoreTests.cpp
    ${CMAKE_SOURCE_DIR}/src/core/FrameClock.cpp
    ${CMAKE_SOURCE_DIR}/src/platform/Platform.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Timer.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Logger.cpp
)

# ---------------------------------------------------------------------------
# Header self-containment
#
# Every public header gets a generated translation unit that includes it and
# nothing else. This is what catches the class of bug that made the engine
# Windows-only in the first place: a header that happens to compile because
# some *other* header included <algorithm> or <d3d11.h> before it, and breaks
# the moment the include order changes or a platform differs.
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# Case-insensitive filename collisions
#
# macOS and Windows use case-insensitive filesystems by default, so two tracked
# files differing only in case cannot both exist in a checkout - one clobbers
# the other, and the resulting breakage never reproduces on Linux. The compat
# layer is the obvious place for this to happen (Windows.h vs windows.h), so it
# is checked at configure time rather than left for someone to hit.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE NEXUS_ALL_TRACKED_FILES
    RELATIVE "${CMAKE_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/compat/*"
    "${CMAKE_SOURCE_DIR}/include/*"
    "${CMAKE_SOURCE_DIR}/src/*"
    "${CMAKE_SOURCE_DIR}/tests/*"
)

set(NEXUS_LOWERCASED_PATHS)
foreach(tracked IN LISTS NEXUS_ALL_TRACKED_FILES)
    string(TOLOWER "${tracked}" tracked_lower)
    if(tracked_lower IN_LIST NEXUS_LOWERCASED_PATHS)
        message(FATAL_ERROR
            "Case-insensitive filename collision on '${tracked}'.\n"
            "Two files differ only by case, which cannot be checked out on "
            "macOS or Windows. Rename one of them.")
    endif()
    list(APPEND NEXUS_LOWERCASED_PATHS "${tracked_lower}")
endforeach()

option(NEXUS_TEST_HEADER_SELF_CONTAINMENT "Compile each public header on its own" ON)

if(NEXUS_TEST_HEADER_SELF_CONTAINMENT)
    file(GLOB NEXUS_PUBLIC_HEADERS "${CMAKE_SOURCE_DIR}/include/*.h")

    # Headers that require a third-party SDK this repository does not ship.
    # They now fail with an explicit #error naming the missing dependency
    # instead of a cascade of unknown-type errors, so there is nothing useful
    # left for this check to verify. Everything else - including headers whose
    # *implementation* is Windows-only - must still parse on every platform.
    set(NEXUS_HEADER_SELFTEST_SKIP
        PhysXEngine.h             # needs the NVIDIA PhysX SDK (ENABLE_PHYSX)
        AdvancedPhysicsEngine.h   # needs Bullet, which is not vendored here
    )

    set(NEXUS_HEADER_TU_SOURCES)
    set(NEXUS_HEADER_TU_COUNT 0)
    set(NEXUS_HEADER_SKIPPED 0)

    foreach(header IN LISTS NEXUS_PUBLIC_HEADERS)
        get_filename_component(header_name "${header}" NAME)
        get_filename_component(header_we "${header}" NAME_WE)

        if(header_name IN_LIST NEXUS_HEADER_SELFTEST_SKIP)
            math(EXPR NEXUS_HEADER_SKIPPED "${NEXUS_HEADER_SKIPPED} + 1")
            continue()
        endif()

        set(generated "${CMAKE_CURRENT_BINARY_DIR}/header_selftest/${header_we}_selftest.cpp")
        file(WRITE "${generated}"
            "// Generated by tests/CMakeLists.txt - do not edit.\n"
            "// Compiles <${header_name}> as the first include in a translation\n"
            "// unit, so any missing include of its own is a compile error here.\n"
            "#include \"${header_name}\"\n"
        )
        list(APPEND NEXUS_HEADER_TU_SOURCES "${generated}")
        math(EXPR NEXUS_HEADER_TU_COUNT "${NEXUS_HEADER_TU_COUNT} + 1")
    endforeach()

    if(NEXUS_HEADER_TU_SOURCES)
        # A library, not an executable: this checks compilation, and there is no
        # entry point to link.
        add_library(NexusHeaderSelfTest STATIC ${NEXUS_HEADER_TU_SOURCES})

        target_include_directories(NexusHeaderSelfTest PRIVATE ${NEXUS_TEST_INCLUDE_DIRS})

        set_target_properties(NexusHeaderSelfTest PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
        )

        message(STATUS "Header self-containment check: ${NEXUS_HEADER_TU_COUNT} public headers "
                       "(${NEXUS_HEADER_SKIPPED} skipped: missing third-party SDK)")
    endif()
endif()

# ---------------------------------------------------------------------------
# Combined header compilation
#
# The self-containment check above compiles each header *alone*, which cannot
# see a conflict between two of them. Compiling all of them into one
# translation unit catches the complementary bug: two headers that each parse
# fine but declare the same name in the same namespace.
#
# That was not hypothetical - Nexus::AudioSystem, Nexus::ParticleSystem and
# Nexus::AISystem were each declared twice, with different definitions, so any
# translation unit unlucky enough to include both headers failed to compile.
# ---------------------------------------------------------------------------
if(NEXUS_TEST_HEADER_SELF_CONTAINMENT AND NEXUS_PUBLIC_HEADERS)
    set(NEXUS_COMBINED_INCLUDES "")
    foreach(header IN LISTS NEXUS_PUBLIC_HEADERS)
        get_filename_component(header_name "${header}" NAME)
        if(header_name IN_LIST NEXUS_HEADER_SELFTEST_SKIP)
            continue()
        endif()
        string(APPEND NEXUS_COMBINED_INCLUDES "#include \"${header_name}\"\n")
    endforeach()

    set(combined "${CMAKE_CURRENT_BINARY_DIR}/header_selftest/all_headers.cpp")
    file(WRITE "${combined}"
        "// Generated by tests/CMakeLists.txt - do not edit.\n"
        "// Every public header in one translation unit: a name declared twice\n"
        "// across two headers is a compile error here.\n"
        "${NEXUS_COMBINED_INCLUDES}"
    )

    add_library(NexusHeaderCombinedTest STATIC "${combined}")
    target_include_directories(NexusHeaderCombinedTest PRIVATE ${NEXUS_TEST_INCLUDE_DIRS})
    set_target_properties(NexusHeaderCombinedTest PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
endif()

# ---------------------------------------------------------------------------
# Engine core compilation without a runtime
#
# Engine.cpp and its dependants are portable source, but they call into a
# runtime - Direct3D 11 on Windows, or the SDL2/OpenGL portable runtime - and
# so can only be linked where one exists (see src/CMakeLists.txt). On a
# non-Windows build without SDL2 there is neither, and they are left out of
# NexusCore.
#
# Compiling them anyway is what stops them drifting into code that only
# builds with one runtime. Where a runtime exists they are part of NexusCore
# and the engine executable, which covers them already.
#
# This target used to be created whenever the platform was not Windows. On
# macOS, where CI has SDL2, that compiled main.cpp with SDL enabled but
# without SDL's include path, and failed.
# ---------------------------------------------------------------------------
if(NOT WIN32 AND NOT NEXUS_PORTABLE_RUNTIME)
    add_library(NexusEngineCoreCompileCheck STATIC
        ${CMAKE_SOURCE_DIR}/src/core/Engine.cpp
        ${CMAKE_SOURCE_DIR}/src/core/EngineErrorRecovery.cpp
        ${CMAKE_SOURCE_DIR}/src/api/NexusC.cpp
        ${CMAKE_SOURCE_DIR}/src/main.cpp
    )

    target_include_directories(NexusEngineCoreCompileCheck PRIVATE
        ${NEXUS_TEST_INCLUDE_DIRS}
        ${CMAKE_SOURCE_DIR}/thirdparty/imgui
        ${CMAKE_SOURCE_DIR}/thirdparty/imgui/backends
    )

    set_target_properties(NexusEngineCoreCompileCheck PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )

    if(NOT MSVC)
        target_compile_options(NexusEngineCoreCompileCheck PRIVATE -Wall -Wextra)
    endif()
endif()

# ---------------------------------------------------------------------------
# Engine smoke test
#
# Runs the real NexusEngine executable - window, renderer, UI, physics, the
# lot - for a fixed number of frames and saves the last one, then checks that
# frame actually shows the demo scene. Exit codes alone cannot tell a working
# renderer from one that clears the screen and draws nothing.
#
# It needs a display. Under CI that is Xvfb via xvfb-run, with Mesa's software
# rasteriser providing OpenGL; on a desktop it uses the session's display.
# With neither, the test is skipped at configure time rather than failing.
# ---------------------------------------------------------------------------
if(NEXUS_PORTABLE_RUNTIME AND TARGET NexusEngine)
    find_program(NEXUS_XVFB_RUN xvfb-run)

    set(NEXUS_SMOKE_CAN_RUN TRUE)
    set(NEXUS_SMOKE_LAUNCHER)
    if(NEXUS_XVFB_RUN)
        set(NEXUS_SMOKE_LAUNCHER "${NEXUS_XVFB_RUN}" -a -s "-screen 0 1280x720x24")
    elseif(NOT DEFINED ENV{DISPLAY} AND NOT DEFINED ENV{WAYLAND_DISPLAY})
        set(NEXUS_SMOKE_CAN_RUN FALSE)
        message(STATUS "Engine smoke test skipped: no display, and xvfb-run was not found")
    endif()

    if(NEXUS_SMOKE_CAN_RUN)
        set(NEXUS_SMOKE_DIR "${CMAKE_CURRENT_BINARY_DIR}/smoke")
        set(NEXUS_SMOKE_FRAME "${NEXUS_SMOKE_DIR}/engine_smoke.png")
        file(MAKE_DIRECTORY "${NEXUS_SMOKE_DIR}")

        add_test(NAME NexusEngineSmoke
            COMMAND ${NEXUS_SMOKE_LAUNCHER}
                    $<TARGET_FILE:NexusEngine> --frames 120 --screenshot "${NEXUS_SMOKE_FRAME}"
            WORKING_DIRECTORY "${NEXUS_SMOKE_DIR}"
        )
        set_tests_properties(NexusEngineSmoke PROPERTIES
            TIMEOUT 180
            FIXTURES_SETUP NexusEngineFrame
            LABELS smoke
        )

        add_executable(NexusScreenshotCheck ScreenshotCheck.cpp)
        target_include_directories(NexusScreenshotCheck PRIVATE ${NEXUS_TEST_INCLUDE_DIRS})
        set_target_properties(NexusScreenshotCheck PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tests
        )
        if(NOT MSVC)
            target_compile_options(NexusScreenshotCheck PRIVATE -Wall -Wextra)
        endif()

        add_test(NAME NexusEngineFrameCheck
            COMMAND NexusScreenshotCheck "${NEXUS_SMOKE_FRAME}")
        set_tests_properties(NexusEngineFrameCheck PROPERTIES
            FIXTURES_REQUIRED NexusEngineFrame
            LABELS smoke
        )

        message(STATUS "Engine smoke test enabled (${NEXUS_SMOKE_FRAME})")
    endif()
endif()
