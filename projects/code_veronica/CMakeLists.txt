cmake_minimum_required(VERSION 3.20)
project(MyGameRecomp
    VERSION 1.5.0
    LANGUAGES C CXX
    DESCRIPTION "Recompiled PS3 game project (ps3recomp)"
)

# ---------------------------------------------------------------------------
# Standards
# ---------------------------------------------------------------------------
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Prefer Ninja if available
if(NOT CMAKE_GENERATOR MATCHES "Ninja" AND NOT DEFINED ENV{CMAKE_GENERATOR})
    message(STATUS "Tip: use -G Ninja for faster builds")
endif()

# ---------------------------------------------------------------------------
# The two directories this project is built from
# ---------------------------------------------------------------------------
# PS3RECOMP_DIR is the toolkit checkout: include/, runtime/, libs/, tools/.
# RECOMP_DIR is where the lifter's output for THIS game lives. They are
# separate on purpose -- a port keeps its generated code in its own tree and
# points at whatever toolkit checkout it is building against:
#
#   cmake -B build -G Ninja \
#         -DPS3RECOMP_DIR=/path/to/ps3recomp \
#         -DRECOMP_DIR=/path/to/my_game/recompiled
#
if(NOT DEFINED PS3RECOMP_DIR)
    # Default: this project is still sitting inside ps3recomp/templates/project/
    get_filename_component(PS3RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../" ABSOLUTE)
endif()
get_filename_component(PS3RECOMP_DIR "${PS3RECOMP_DIR}" ABSOLUTE)

set(RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/recompiled" CACHE PATH
    "Directory holding the lifter's output: ppu_recomp.h and the lifted sources")
get_filename_component(RECOMP_DIR "${RECOMP_DIR}" ABSOLUTE)

message(STATUS "ps3recomp SDK:   ${PS3RECOMP_DIR}")
message(STATUS "Lifted output:   ${RECOMP_DIR}")

if(NOT EXISTS "${RECOMP_DIR}/ppu_recomp.h")
    message(FATAL_ERROR
        "No ppu_recomp.h in ${RECOMP_DIR}.\n"
        "That header and the lifted sources beside it are what "
        "tools/ppu_lifter.py writes. Run the lifter, drop its output there, "
        "or point -DRECOMP_DIR= at wherever it already is.")
endif()

# The lifted translation units. A game's lift is hundreds of generated files,
# so they are globbed rather than listed; re-run CMake after a fresh lift.
file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS
    "${RECOMP_DIR}/*.c"
    "${RECOMP_DIR}/*.cpp"
)
if(NOT RECOMP_SOURCES)
    message(FATAL_ERROR
        "${RECOMP_DIR} has a ppu_recomp.h but no .c or .cpp beside it. The "
        "lifted functions and the function table live in those; without them "
        "there is nothing to run.")
endif()
list(LENGTH RECOMP_SOURCES RECOMP_SOURCE_COUNT)
message(STATUS "Lifted sources:  ${RECOMP_SOURCE_COUNT} file(s)")

# ---------------------------------------------------------------------------
# ps3recomp runtime library
# ---------------------------------------------------------------------------
# Built from source as a subdirectory rather than imported as a prebuilt
# archive. A static library carries none of its own link requirements, so an
# imported one arrives without SDL2, pthreads, the Metal frameworks or the
# Winsock/XInput imports -- the link then fails on every platform for a
# different reason. add_subdirectory hands all of that over with the target.
# CV_CPU_COMPAT: the build for processors without AVX2 (Sandy/Ivy Bridge,
# AMD FX, Nehalem...). Everything is built for SSE4.1 (with SSSE3: pshufb is
# what shufb needs), the SPU code included, and the executables are named
# *_SSE4.exe. The normal AVX2 executable starts this one by itself when the
# processor lacks a Haswell feature (cpu_tier.cpp), so a player never picks.
option(CV_CPU_COMPAT "Build the SSE4.1 executables for processors without AVX2" OFF)
if(CV_CPU_COMPAT AND CMAKE_C_COMPILER_ID MATCHES "Clang" AND MSVC)
    add_compile_options("-msse4.1")
endif()
# CV_CPU_UNIFIED (default): one executable per region for every processor. The
# lifted SPU images are built twice, for AVX2 and for SSE4.1 (a renamed copy,
# tools/spu_cpu_variant.py), and spu_cpu_select.c registers the one this
# processor runs. The SPU runtime is built once, for SSE4.1. No *_SSE4.exe.
option(CV_CPU_UNIFIED "One executable with AVX2 and SSE4.1 SPU code, chosen at start" ON)
if(CV_CPU_COMPAT OR NOT WIN32 OR NOT (CMAKE_C_COMPILER_ID MATCHES "Clang" AND MSVC))
    set(CV_CPU_UNIFIED OFF)
endif()
# cpu_tier.cpp already refuses a processor without SSE4.1, so the unified build
# may use it everywhere (PPU code, RSX, runtime), not only in the SPU code. The
# check itself runs before anything else and stays at the baseline.
if(CV_CPU_UNIFIED)
    add_compile_options("-msse4.1")
    set_property(SOURCE cpu_tier.cpp APPEND PROPERTY COMPILE_OPTIONS "-mno-sse3")
endif()

# What a recorded play session says about which code runs most: the compiler lays
# out and inlines for it. Only counts per function, nothing of the game. Without
# the file the build is a normal one. Recorded with the Japanese version; the
# other two are the same recording with that region's addresses (tools/pgo_regiao.py).
if(CV_REGION STREQUAL "JP")
    set(CV_PGO_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/pgo/jogo.profdata")
elseif(CV_REGION STREQUAL "US")
    set(CV_PGO_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/pgo/jogo-us.profdata")
else()
    set(CV_PGO_DEFAULT "${CMAKE_CURRENT_SOURCE_DIR}/pgo/jogo-eu.profdata")
endif()
set(CV_PGO_PROFILE "${CV_PGO_DEFAULT}" CACHE FILEPATH "clang profile used to optimize the build; empty: none")
if(CV_PGO_PROFILE AND EXISTS "${CV_PGO_PROFILE}" AND WIN32 AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    message(STATUS "PGO profile: ${CV_PGO_PROFILE}")
    add_compile_options("-fprofile-instr-use=${CV_PGO_PROFILE}" -Wno-profile-instr-unprofiled
        -Wno-profile-instr-out-of-date -Wno-backend-plugin "SHELL:-mllvm -pgso=false"
        "SHELL:-mllvm -inlinecold-threshold=225" "SHELL:-mllvm -inline-cold-callsite-threshold=225")
endif()

add_subdirectory("${PS3RECOMP_DIR}" "${CMAKE_BINARY_DIR}/ps3recomp_sdk"
                 EXCLUDE_FROM_ALL)

# The FMV audio tasks still execute through the SPU interpreter. Building its
# instruction loop with /Od cannot sustain a 5.33 ms audio-block deadline.
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND MSVC)
    set_property(SOURCE
        "${PS3RECOMP_DIR}/runtime/spu/spu_interp.c"
        "${PS3RECOMP_DIR}/runtime/spu/spu_channels.c"
        "${PS3RECOMP_DIR}/runtime/spu/spu_coherency.c"
        "${PS3RECOMP_DIR}/runtime/spu/spu_workload.c"
        TARGET_DIRECTORY ps3recomp_runtime
        APPEND PROPERTY COMPILE_OPTIONS "/O2" "/Ob2")
endif()

# SPU_ARCH (default AVX2): /arch for the lifted SPU code and the runtime's SPU
# files (interpreter, DMA, channels). Without it they built for bare SSE2 --
# shufb fell back to its byte loop and every fma was a call into ucrt's
# software fmaf -- and Code Veronica's audio mixer could not finish a 10.7 ms
# round in the 3D cutscenes. Contraction stays off: only the SPU's own fma
# instructions fuse. Empty = SSE2.
set(SPU_ARCH "AVX2" CACHE STRING "clang-cl /arch for SPU code (empty = SSE2)")
# The compatibility build takes SSE4.1 from add_compile_options above instead.
set(SPU_ARCH_FLAGS "")
#   SPU_COMPAT_FLAGS: the SSE4.1 copy of the lifted images (CV_CPU_UNIFIED).
#   SPU_RUNTIME_FLAGS: the SPU runtime, shared by both copies there.
set(SPU_COMPAT_FLAGS "")
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND MSVC)
    if(CV_CPU_COMPAT)
        set(SPU_ARCH_FLAGS "/clang:-ffp-contract=off")
    elseif(SPU_ARCH)
        set(SPU_ARCH_FLAGS "/arch:${SPU_ARCH}" "/clang:-ffp-contract=off")
    endif()
    if(CV_CPU_UNIFIED)
        set(SPU_COMPAT_FLAGS "-msse4.1" "/clang:-ffp-contract=off")
    endif()
endif()
set(SPU_RUNTIME_FLAGS ${SPU_ARCH_FLAGS})
if(CV_CPU_UNIFIED)
    set(SPU_RUNTIME_FLAGS ${SPU_COMPAT_FLAGS})
endif()
if(SPU_RUNTIME_FLAGS)
    file(GLOB SPU_RUNTIME_SOURCES "${PS3RECOMP_DIR}/runtime/spu/*.c")
    set_property(SOURCE ${SPU_RUNTIME_SOURCES}
        TARGET_DIRECTORY ps3recomp_runtime
        APPEND PROPERTY COMPILE_OPTIONS ${SPU_RUNTIME_FLAGS})
endif()

# ---------------------------------------------------------------------------
# The HLE NID table
# ---------------------------------------------------------------------------
# Maps each firmware import NID onto the handler in the runtime that answers
# it. A port may keep a hand-curated one beside its lift; otherwise generate
# the canonical every-module table, which is what the toolkit's own boot
# harness uses.
if(EXISTS "${RECOMP_DIR}/ppu_hle_nids.cpp")
    set(HLE_NID_TABLE "${RECOMP_DIR}/ppu_hle_nids.cpp")
    message(STATUS "HLE NID table:   ${HLE_NID_TABLE}")
else()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(HLE_NID_TABLE "${CMAKE_CURRENT_BINARY_DIR}/ppu_hle_nids.cpp")
    add_custom_command(
        OUTPUT "${HLE_NID_TABLE}"
        COMMAND "${Python3_EXECUTABLE}"
                "${PS3RECOMP_DIR}/tools/gen_hle_nids.py"
                --out "${HLE_NID_TABLE}" --all
        DEPENDS "${PS3RECOMP_DIR}/tools/gen_hle_nids.py"
                "${PS3RECOMP_DIR}/tools/nid_database.py"
                "${PS3RECOMP_DIR}/libs/spurs/cellSpurs.c"
                "${PS3RECOMP_DIR}/libs/spurs/cellFiber.c"
                "${PS3RECOMP_DIR}/libs/codec/cellPamf.c"
                "${PS3RECOMP_DIR}/libs/codec/cellDmux.c"
                "${PS3RECOMP_DIR}/libs/codec/cellVdec.c"
                "${PS3RECOMP_DIR}/libs/codec/cellAdec.c"
        COMMENT "Generating the HLE NID -> handler table")
    message(STATUS "HLE NID table:   generated (every module)")
endif()

# ---------------------------------------------------------------------------
# The game executable
# ---------------------------------------------------------------------------
# The PPU boot scaffold is compiled here rather than taken from the runtime
# library: every one of these files #includes the lifter's per-game
# ppu_recomp.h, so they can only be built against a particular lift.
set(PS3RECOMP_SCAFFOLD
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_loader.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_hle.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_fs.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_sysprx.cpp"
)

# ---------------------------------------------------------------------------
# Lifted SPU images (optional)
# ---------------------------------------------------------------------------
# A title that runs SPU work gets its images lifted into <SPU_DIR>/<image>/ by
# tools/spu_lifter.py, with a registration TU generated by
# tools/build_spu_workloads.py. cellSpurs dispatches them by content
# fingerprint, so the generated table is keyed to the images THIS build ships:
# a table generated from another release registers signatures that can never
# match, which is worse than shipping none. Both the table and the job-module
# registry self-register from constructors and are therefore optional -- a tree
# that has not lifted its SPU images yet configures and links without them.
set(SPU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/spu" CACHE PATH
    "Directory holding the lifted SPU images (<SPU_DIR>/<image>/spu_recomp.c)")
option(PORT_ENABLE_SPU "Compile and register the title's lifted SPU images" ON)

set(SPU_SOURCES "")
if(PORT_ENABLE_SPU)
    file(GLOB SPU_LIFTED CONFIGURE_DEPENDS "${SPU_DIR}/*/spu_recomp.c")
    if(SPU_LIFTED)
        list(LENGTH SPU_LIFTED SPU_IMAGE_COUNT)
        message(STATUS "Lifted SPU:      ${SPU_IMAGE_COUNT} image(s)")
        # The musttail indirect-branch fast path. Excluded from the runtime
        # library on purpose (see the SDK root CMakeLists): it must be built
        # here, by clang, or the tail call degrades to a plain call and a guest
        # loop that branches indirectly walks the thread stack off its guard
        # page a few thousand iterations in.
        list(APPEND SPU_SOURCES ${SPU_LIFTED}
             "${PS3RECOMP_DIR}/runtime/spu/spu_dispatch_mt.c")
        # Build-local SPU trampoline elimination + superblock stitching, every image
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        set(SPU_OPT_DIR "${CMAKE_CURRENT_BINARY_DIR}/spu_opt")
        set(SPU_OPT_OUTPUTS "")
        foreach(SPU_IMG_ORIG IN LISTS SPU_LIFTED)
            get_filename_component(SPU_OPT_IMG "${SPU_IMG_ORIG}" DIRECTORY)
            get_filename_component(SPU_OPT_IMG "${SPU_OPT_IMG}" NAME)
            set(SPU_IMG_OPT "${SPU_OPT_DIR}/${SPU_OPT_IMG}/spu_recomp.c")
            set(SPU_IMG_EXTRA "")
            if(SPU_OPT_IMG MATCHES "^spu_002[02]_at_")   # the two that take interrupts
                set(SPU_IMG_EXTRA "--allow-irq")
            endif()
            add_custom_command(
                OUTPUT "${SPU_IMG_OPT}"
                COMMAND "${Python3_EXECUTABLE}" -I
                        "${CMAKE_CURRENT_SOURCE_DIR}/tools/cv_spu_fast.py"
                        --input "${SPU_IMG_ORIG}"
                        --output "${SPU_IMG_OPT}"
                        ${SPU_IMG_EXTRA}
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/cv_spu_fast.py"
                        "${SPU_IMG_ORIG}"
                COMMENT "Optimizing SPU ${SPU_OPT_IMG} (superblock + musttail + inline drain)"
                VERBATIM)
            list(REMOVE_ITEM SPU_SOURCES "${SPU_IMG_ORIG}")
            list(APPEND SPU_SOURCES "${SPU_IMG_OPT}")
            list(APPEND SPU_OPT_OUTPUTS "${SPU_IMG_OPT}")
        endforeach()
        # Generated beside the lift; each is present only once its generator
        # has been run, so each is included only if it is actually here.
        foreach(gen IN ITEMS spu_workloads.c jobmods_register.c taskset_policy_bytes.c)
            if(EXISTS "${SPU_DIR}/${gen}")
                if(NOT (CV_CPU_UNIFIED AND gen STREQUAL "spu_workloads.c"))
                    list(APPEND SPU_SOURCES "${SPU_DIR}/${gen}")
                endif()
            else()
                message(STATUS "  (no ${gen} -- not registered)")
            endif()
        endforeach()
        # CV_CPU_UNIFIED: the registration table without its constructor
        # (AVX2), and a renamed SSE4.1 copy of every image and of the table.
        set(SPU_COMPAT_SOURCES "")
        if(CV_CPU_UNIFIED)
            if(NOT EXISTS "${SPU_DIR}/spu_workloads.c")
                message(FATAL_ERROR "CV_CPU_UNIFIED needs ${SPU_DIR}/spu_workloads.c")
            endif()
            find_package(Python3 COMPONENTS Interpreter REQUIRED)
            set(SPU_VARIANT_DIR "${CMAKE_CURRENT_BINARY_DIR}/spu_sse4")
            set(SPU_VARIANT_OUTPUTS "${SPU_VARIANT_DIR}/spu_workloads_avx2.c"
                                    "${SPU_VARIANT_DIR}/spu_workloads_sse4.c")
            foreach(lifted IN LISTS SPU_LIFTED)
                get_filename_component(image_dir "${lifted}" DIRECTORY)
                get_filename_component(image "${image_dir}" NAME)
                list(APPEND SPU_VARIANT_OUTPUTS "${SPU_VARIANT_DIR}/${image}/spu_recomp.c")
                list(APPEND SPU_COMPAT_SOURCES "${SPU_VARIANT_DIR}/${image}/spu_recomp.c")
                if(EXISTS "${image_dir}/spu_recomp.h")
                    list(APPEND SPU_VARIANT_OUTPUTS "${SPU_VARIANT_DIR}/${image}/spu_recomp.h")
                endif()
            endforeach()
            file(GLOB SPU_LIFTED_HEADERS CONFIGURE_DEPENDS "${SPU_DIR}/*/spu_recomp.h")
            add_custom_command(
                OUTPUT ${SPU_VARIANT_OUTPUTS}
                COMMAND "${Python3_EXECUTABLE}" -I
                        "${CMAKE_CURRENT_SOURCE_DIR}/tools/spu_cpu_variant.py"
                        --spu-dir "${SPU_DIR}" --out-dir "${SPU_VARIANT_DIR}"
                        --opt-dir "${SPU_OPT_DIR}"
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/spu_cpu_variant.py"
                        "${SPU_DIR}/spu_workloads.c" ${SPU_LIFTED} ${SPU_LIFTED_HEADERS} ${SPU_OPT_OUTPUTS}
                COMMENT "Generating the SSE4.1 copy of the lifted SPU code"
                VERBATIM)
            list(APPEND SPU_SOURCES "${SPU_VARIANT_DIR}/spu_workloads_avx2.c")
            list(APPEND SPU_COMPAT_SOURCES "${SPU_VARIANT_DIR}/spu_workloads_sse4.c")
            list(APPEND SPU_SOURCES ${SPU_COMPAT_SOURCES})
            message(STATUS "Lifted SPU:      AVX2 and SSE4.1 copies (CV_CPU_UNIFIED)")
        endif()
    else()
        message(STATUS "Lifted SPU:      none found in ${SPU_DIR}")
    endif()
endif()

# Which EBOOT RECOMP_DIR holds: EU (NPEB00553, the default) or JP
# (NPJB00135). The port's own guest addresses follow it (cv_version.h); the
# JP build is CodeVeronicaPort_JP.exe, beside the EU one (build-release-jp.cmd).
set(CV_REGION "EU" CACHE STRING "Game version of the lift in RECOMP_DIR: EU, JP or US")
set_property(CACHE CV_REGION PROPERTY STRINGS EU JP US)
string(TOLOWER "${CV_REGION}" CV_REGION_LC)
option(CV_APPEARANCE "Separate character appearance build" OFF)
option(CV_CHARACTERS "Character appearance menu in normal play builds" ON)
if(CV_APPEARANCE AND NOT WIN32)
    message(FATAL_ERROR "Appearance rendering requires Windows")
endif()

# Guest OPTION menu hooks: create a build-local copy of only the affected
# lifted units. Direct and indirect guest calls keep their original names;
# the renamed bodies remain available to native_pc_menu.cpp as originals.
if(WIN32)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(CV_MENU_HOOK_SCRIPT "${PS3RECOMP_DIR}/tools/cv_native_menu_hooks.py")
    if(CV_APPEARANCE OR CV_CHARACTERS)
        set(CV_MENU_HOOK_SCRIPT "${PS3RECOMP_DIR}/tools/cv_appearance_hooks.py")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CV_MENU_HOOK_SCRIPT}")
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CV_MENU_HOOK_SCRIPT}" --discover "${RECOMP_DIR}"
                            --region "${CV_REGION_LC}"
        RESULT_VARIABLE CV_MENU_DISCOVERY_RESULT OUTPUT_VARIABLE CV_MENU_UNITS
        ERROR_VARIABLE CV_MENU_DISCOVERY_ERROR OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT CV_MENU_DISCOVERY_RESULT EQUAL 0)
        message(FATAL_ERROR "Cannot locate native menu hooks: ${CV_MENU_DISCOVERY_ERROR}")
    endif()
    foreach(CV_MENU_UNIT IN LISTS CV_MENU_UNITS)
        get_filename_component(CV_MENU_UNIT_NAME "${CV_MENU_UNIT}" NAME)
        set(CV_MENU_PATCHED "${CMAKE_CURRENT_BINARY_DIR}/native_menu_lift/${CV_MENU_UNIT_NAME}")
        add_custom_command(OUTPUT "${CV_MENU_PATCHED}"
            COMMAND "${Python3_EXECUTABLE}" "${CV_MENU_HOOK_SCRIPT}"
                    --input "${CV_MENU_UNIT}" --output "${CV_MENU_PATCHED}" --region "${CV_REGION_LC}"
            DEPENDS "${CV_MENU_UNIT}" "${CV_MENU_HOOK_SCRIPT}" "${PS3RECOMP_DIR}/tools/cv_native_menu_hooks.py" "${PS3RECOMP_DIR}/tools/cv_lift_lean.py" "${PS3RECOMP_DIR}/tools/cv_lift_flags.py" VERBATIM)
        list(REMOVE_ITEM RECOMP_SOURCES "${CV_MENU_UNIT}" "${RECOMP_DIR}/${CV_MENU_UNIT_NAME}")
        list(APPEND RECOMP_SOURCES "${CV_MENU_PATCHED}")
    endforeach()
endif()
add_executable(${PROJECT_NAME}
    main.cpp
    $<$<PLATFORM_ID:Windows>:cpu_tier.cpp>
    $<$<PLATFORM_ID:Windows>:cv_host_tuning.cpp>
    $<$<PLATFORM_ID:Windows>:cv_hang_watch.cpp>
    $<$<BOOL:${CV_CPU_UNIFIED}>:spu_cpu_select.c>
    $<$<PLATFORM_ID:Windows>:cv_discord.cpp>
    launcher.cpp
    cv_texture_export.cpp
    cv_srt.cpp
    cv_combat_hud.cpp
    $<$<PLATFORM_ID:Windows>:cv_modern.cpp>
    cv_manual_reload.cpp
    cv_quick_select.cpp
    cv_srt_data.cpp
    cv_cheats.cpp
    cv_enhanced_settings.cpp
    cv_srt_icons.cpp
    cv_srt_i18n.cpp
    button_icons.cpp
    log_viewer.cpp
    cv_updater.cpp
    $<$<PLATFORM_ID:Windows>:cv_trophies.cpp>
    stubs.cpp
    ${PS3RECOMP_SCAFFOLD}
    ${HLE_NID_TABLE}
    ${RECOMP_SOURCES}
    ${SPU_SOURCES}
)

# The lifted SPU sources use bare #include "spu_context.h". Scope that include
# directory (and their flags) to those TUs alone: adding it to the whole target
# changes the compile command of every lifted PPU TU, and those are large enough
# that the needless rebuild is measured in tens of minutes.
#   SPU_USE_DISPATCH_MT -- route SPU_IB_DISPATCH through the musttail path.
#   -O2                 -- the target-wide -O1 exists for the huge PPU TUs; the
#                          SPU sources are small and decode-hot, so they get
#                          full optimization. The last -O on the line wins.
if(SPU_SOURCES)
    set_source_files_properties(${SPU_SOURCES} PROPERTIES
        INCLUDE_DIRECTORIES "${PS3RECOMP_DIR}/runtime/spu"
        COMPILE_DEFINITIONS SPU_USE_DISPATCH_MT)
    if(NOT MSVC OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(${SPU_SOURCES} PROPERTIES COMPILE_OPTIONS "-O2")
        # CV_CPU_UNIFIED: AVX2 for the original images and their table only;
        # the SSE4.1 copy and the shared musttail dispatcher run everywhere.
        set(SPU_AVX2_SOURCES ${SPU_SOURCES})
        if(CV_CPU_UNIFIED)
            set(SPU_SHARED_SOURCES ${SPU_COMPAT_SOURCES} "${PS3RECOMP_DIR}/runtime/spu/spu_dispatch_mt.c")
            list(REMOVE_ITEM SPU_AVX2_SOURCES ${SPU_SHARED_SOURCES})
            set_property(SOURCE ${SPU_SHARED_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
                ${SPU_COMPAT_FLAGS})
        endif()
        if(SPU_ARCH_FLAGS)   # see SPU_ARCH above
            set_property(SOURCE ${SPU_AVX2_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
                ${SPU_ARCH_FLAGS})
        endif()
    endif()
endif()

# Launcher art: every image in launcher_art/ becomes an RCDATA resource named
# after the file (banner.jpg -> BANNER), and icon.ico becomes the program icon
# (resource 1: Explorer, taskbar, both windows). The cover and the icon are the
# title's own artwork and are not in the repository; without them the launcher
# draws a plain banner and the exe keeps the default icon.
if(WIN32)
    set(CV_MENU_SOURCE native_pc_menu.cpp)
    # Native zlib 1.3.2 (used by cv_fast_door.cpp inflate and appearance tools).
    add_library(cv_appearance_zlib STATIC
        "${PS3RECOMP_DIR}/third_party/zlib/adler32.c"
        "${PS3RECOMP_DIR}/third_party/zlib/compress.c"
        "${PS3RECOMP_DIR}/third_party/zlib/crc32.c"
        "${PS3RECOMP_DIR}/third_party/zlib/deflate.c"
        "${PS3RECOMP_DIR}/third_party/zlib/inffast.c"
        "${PS3RECOMP_DIR}/third_party/zlib/inflate.c"
        "${PS3RECOMP_DIR}/third_party/zlib/inftrees.c"
        "${PS3RECOMP_DIR}/third_party/zlib/trees.c"
        "${PS3RECOMP_DIR}/third_party/zlib/zutil.c")
    target_include_directories(cv_appearance_zlib PUBLIC "${PS3RECOMP_DIR}/third_party/zlib")
    target_compile_definitions(cv_appearance_zlib PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(${PROJECT_NAME} PRIVATE cv_appearance_zlib)
    if(CV_APPEARANCE OR CV_CHARACTERS)
        set(CV_MENU_SOURCE cv_appearance_menu.cpp cv_recomp_ui.cpp cv_recomp_screen.cpp)
        add_executable(code_veronica_appearance_prepare_tests EXCLUDE_FROM_ALL
            tests/test_appearance_prepare.cpp cv_appearance_prepare.cpp
            cv_appearance_assets.cpp cv_appearance_mesh.cpp cv_appearance_skin_data.cpp
            cv_appearance_preview.cpp cv_appearance_menu_preview.cpp)
        target_include_directories(code_veronica_appearance_prepare_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/include"
            "${PS3RECOMP_DIR}/libs/codec" "${PS3RECOMP_DIR}/libs/video")
        target_link_libraries(code_veronica_appearance_prepare_tests PRIVATE cv_appearance_zlib)
        add_executable(code_veronica_skin_pieces_tests EXCLUDE_FROM_ALL
            tests/test_skin_pieces.cpp cv_appearance_prepare.cpp cv_appearance_assets.cpp cv_appearance_mesh.cpp
            cv_appearance_skin_data.cpp cv_appearance_preview.cpp)
        target_include_directories(code_veronica_skin_pieces_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/include"
            "${PS3RECOMP_DIR}/libs/codec" "${PS3RECOMP_DIR}/libs/video")
        target_link_libraries(code_veronica_skin_pieces_tests PRIVATE cv_appearance_zlib)

        target_sources(${PROJECT_NAME} PRIVATE cv_appearance_assets.cpp cv_appearance_mesh.cpp
            cv_appearance_preview.cpp cv_appearance_menu_preview.cpp cv_appearance_runtime.cpp cv_appearance_prepare.cpp cv_appearance_skins.cpp
 cv_appearance_skin_data.cpp
            cv_se_log.cpp)
        set_source_files_properties(cv_appearance_assets.cpp cv_appearance_prepare.cpp PROPERTIES INCLUDE_DIRECTORIES "${PS3RECOMP_DIR}/libs/codec")
    endif()
    target_sources(${PROJECT_NAME} PRIVATE ${CV_MENU_SOURCE} boot_skip.cpp cv_fast_door.cpp cv_test_tools.cpp cv_save_library.cpp cv_archives_ui.cpp cv_fps_experimental.cpp cv_cutscene_skip.cpp cv_play_time.cpp cv_native_libc.cpp cv_native_math.cpp cv_native_heavy.cpp cv_focus_pause.cpp cv_items.cpp cv_item_menu.cpp)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/SAVE-LIBRARY-NOTICES.txt"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/SAVE-LIBRARY-NOTICES.txt")
    file(GLOB LAUNCHER_ART CONFIGURE_DEPENDS
         "${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/*.png"
         "${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/*.jpg"
         "${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/*.ttf")
    set(_launcher_rc "")
    foreach(_f IN LISTS LAUNCHER_ART)
        get_filename_component(_n "${_f}" NAME_WE)
        string(TOUPPER "${_n}" _n)
        string(APPEND _launcher_rc "${_n} RCDATA \"${_f}\"
")
    endforeach()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/icon.ico")
        list(APPEND LAUNCHER_ART "${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/icon.ico")
        string(APPEND _launcher_rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/launcher_art/icon.ico\"
")
    endif()
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc" "${_launcher_rc}")
    # An image redrawn under the same name rebuilds the resources too.
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc" PROPERTIES OBJECT_DEPENDS "${LAUNCHER_ART}")
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc")
    set_source_files_properties(launcher.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${PS3RECOMP_DIR}/libs/input")
endif()

# app.rc carries the icon, the version block and the manifest, and needs a
# resource compiler. Listing it as a source on a host that has none is not a
# link error, it is a "no rule to make" for a file nothing can consume.
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    "${RECOMP_DIR}"                            # the generated ppu_recomp.h
    "${PS3RECOMP_DIR}/include"
    "${PS3RECOMP_DIR}/runtime/ppu"
    "${PS3RECOMP_DIR}/runtime/spu"
    "${PS3RECOMP_DIR}/runtime/memory"
    "${PS3RECOMP_DIR}/runtime/syscalls"
    "${PS3RECOMP_DIR}/runtime/platform"        # win32_compat.h and friends
    "${PS3RECOMP_DIR}/libs/video"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    ps3recomp_runtime
)

# The runtime is C++, and on Apple also Objective-C. Letting CMake infer the
# link language from the generated C would leave the C++ standard library out.
set_target_properties(${PROJECT_NAME} PROPERTIES LINKER_LANGUAGE CXX)

# The executable name. The CMake target keeps its old name (MyGameRecomp) so
# existing build folders only relink; the launcher's k_versions, the
# packaging script and the LiveSplit script use these file names.
set(CV_EXE_NAME "CodeVeronicaPort")
set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${CV_EXE_NAME}")

# The Japanese build: its own guest addresses (cv_version.h) and its own name,
# so both executables share one folder (DLLs, launcher settings, caches).
if(CV_REGION_LC STREQUAL "jp")
    target_compile_definitions(${PROJECT_NAME} PRIVATE CV_REGION_JP=1)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${CV_EXE_NAME}_JP")
elseif(CV_REGION_LC STREQUAL "us")
    target_compile_definitions(${PROJECT_NAME} PRIVATE CV_REGION_US=1)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${CV_EXE_NAME}_US")
elseif(NOT CV_REGION_LC STREQUAL "eu")
    message(FATAL_ERROR "CV_REGION must be EU, JP or US, not ${CV_REGION}")
endif()

# The compatibility build sits beside the normal one as *_SSE4.exe.
if(CV_CPU_UNIFIED)
    set_property(SOURCE cpu_tier.cpp APPEND PROPERTY COMPILE_DEFINITIONS CV_CPU_UNIFIED=1)
endif()
if(CV_CPU_COMPAT)
    target_compile_definitions(${PROJECT_NAME} PRIVATE CV_CPU_COMPAT=1)
    get_target_property(CV_OUT_NAME ${PROJECT_NAME} OUTPUT_NAME)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${CV_OUT_NAME}_SSE4")
endif()

# Windows system import libraries. dbghelp symbolizes crash-handler addresses
# against the PDB, user32 and gdi32 are what the backend's window and its GDI
# present are made of, and winmm is timeBeginPeriod. None of the four names
# anything a POSIX linker can find; the D3D12 backend's own imports come in
# through the #pragma comment(lib) in libs/video/rsx_d3d12_backend.c.
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        dbghelp
        user32
        gdi32
        winmm
        dxguid  # IID_IDXGIFactory6 (D3D12 adapter pick); the optimized link needs it
    )
endif()

# ---------------------------------------------------------------------------
# Compiler-specific flags
# ---------------------------------------------------------------------------
if(MSVC)
    # Keep CRT host-header settings off the large generated guest units.
    get_target_property(CV_HOST_SOURCES ${PROJECT_NAME} SOURCES)
    list(REMOVE_ITEM CV_HOST_SOURCES ${RECOMP_SOURCES} ${SPU_SOURCES})
    set_property(SOURCE ${CV_HOST_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(${PROJECT_NAME} PRIVATE
        $<IF:$<BOOL:${MSVC}>,/clang:-Wall,-Wall> -Wextra -Wno-unused-parameter
        -fno-strict-aliasing
    )
elseif(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE
        /W3 /wd4100 /wd4244 /wd4267
        /Zc:__cplusplus         # report correct __cplusplus value
        # ppu_recomp.h defines PPU_FENCE, the lowering of the guest's
        # sync/lwsync/eieio/isync, and in C that is <stdatomic.h>. The lifter
        # writes C++ by default, but --single-file writes ppu_recomp.c, and a
        # port that took it would not compile without this. The runtime's own
        # build already carries the same flag for the same reason.
        /experimental:c11atomics
    )
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# The lifted translation units are machine-generated and can run to hundreds of
# thousands of lines each, so they get their own flags:
#
#   - warnings off. They are about generated code and nobody will act on them,
#     and at this volume they bury the diagnostics that matter.
#   - no floating-point contraction. arm64 fuses a multiply and an add by
#     default; a PPC fmadd is spelt as one where the lifter means one.
#   - /bigobj on MSVC. A single lifted file routinely passes the 65,536-section
#     limit of the default object format.
if(MSVC)
    set_source_files_properties(${RECOMP_SOURCES} PROPERTIES
        COMPILE_OPTIONS "/w;/bigobj")
else()
    set_source_files_properties(${RECOMP_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-w;-ffp-contract=off")
endif()

# Lifted loads and stores take the inline fast path in the generated
# preamble (see "Inline guest memory access" there) instead of a call per
# access. -DPPU_VM_INLINE=OFF builds the old call-per-access code.
option(PPU_VM_INLINE "Inline guest memory access in lifted code" ON)
if(PPU_VM_INLINE)
    set_property(SOURCE ${RECOMP_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS PPU_VM_INLINE=1)
    option(PPU_VM_LEAN "Lifted accesses without the diagnostic checks" ON)
    if(PPU_VM_LEAN)
        set_property(SOURCE ${RECOMP_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS PPU_VM_LEAN=1)
    endif()
endif()

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)

# FFmpeg 7.1 headers; matching shared libraries are packaged beside the executable.
target_sources(ps3recomp_runtime PRIVATE "${PS3RECOMP_DIR}/libs/codec/cv_ffmpeg.c")
target_include_directories(ps3recomp_runtime PRIVATE "${PS3RECOMP_DIR}/third_party/ffmpeg/include")
# Debug info for the runtime only (not the lifted game code, which would make
# the link enormous): profiler samples then resolve to exact functions,
# static ones included, with llvm-symbolizer. The /OPT flags keep the release
# link identical to one without /DEBUG.
if(MSVC)
    target_compile_options(ps3recomp_runtime PRIVATE /Z7)
    target_link_options(${PROJECT_NAME} PRIVATE /DEBUG /OPT:REF /OPT:ICF)
endif()

foreach(FFMPEG_DLL avcodec-61.dll avutil-59.dll swscale-8.dll swresample-5.dll)
    add_custom_command(TARGET MyGameRecomp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PS3RECOMP_DIR}/third_party/ffmpeg/bin/${FFMPEG_DLL}"
        "$<TARGET_FILE_DIR:MyGameRecomp>/${FFMPEG_DLL}")
endforeach()

# Opt-in regression check, built only through build-release.cmd when
# CV_FP_TESTS=1. It has no game assets, runtime or graphics-device dependency.
add_executable(code_veronica_fp_tests EXCLUDE_FROM_ALL
    "${PS3RECOMP_DIR}/libs/video/tests/test_fp_decompiler.c"
    "${PS3RECOMP_DIR}/libs/video/rsx_fp_decompiler.c")
target_include_directories(code_veronica_fp_tests PRIVATE "${PS3RECOMP_DIR}/include")
if(WIN32)
    add_executable(code_veronica_spu_fault_tests EXCLUDE_FROM_ALL
        "${PS3RECOMP_DIR}/runtime/spu/tests/test_spu_fault_snapshot.c"
        "${PS3RECOMP_DIR}/runtime/spu/spu_fault_snapshot.c")
    target_compile_options(code_veronica_spu_fault_tests PRIVATE /UNDEBUG)
    add_executable(code_veronica_spu_pool_tests EXCLUDE_FROM_ALL
        "${PS3RECOMP_DIR}/runtime/spu/tests/test_spu_task_pool.c")
    target_compile_options(code_veronica_spu_pool_tests PRIVATE /UNDEBUG)
    add_executable(code_veronica_spu_schedule_tests EXCLUDE_FROM_ALL
        "${PS3RECOMP_DIR}/runtime/spu/tests/test_spu_taskset_schedule.c"
        "${PS3RECOMP_DIR}/runtime/spu/spu_taskset_schedule.c")
    target_compile_options(code_veronica_spu_schedule_tests PRIVATE /Gy /UNDEBUG)
    target_link_options(code_veronica_spu_schedule_tests PRIVATE /OPT:REF)
    add_executable(code_veronica_dxc_tests EXCLUDE_FROM_ALL
        "${PS3RECOMP_DIR}/libs/video/tests/test_dxc.cpp"
        "${PS3RECOMP_DIR}/libs/video/rsx_dxc.cpp")
    target_link_libraries(code_veronica_dxc_tests PRIVATE d3d12 d3dcompiler dxgi)
endif()

if(CV_APPEARANCE)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${CV_EXE_NAME}_${CV_REGION}_Characters")
endif()

# Exercises real callback-driven reads/writes in isolated temporary folders.
add_executable(code_veronica_save_tests EXCLUDE_FROM_ALL
    "${PS3RECOMP_DIR}/libs/system/tests/test_savedata_io.c")
target_include_directories(code_veronica_save_tests PRIVATE "${PS3RECOMP_DIR}/include")
if(MSVC)
    target_compile_options(code_veronica_save_tests PRIVATE /Gy /UNDEBUG)
    target_link_options(code_veronica_save_tests PRIVATE /OPT:REF)
else()
    target_compile_options(code_veronica_save_tests PRIVATE -UNDEBUG)
endif()

# Launcher updater: version order, protected paths, releases JSON, and a
# local download -> install -> cleanup in %TEMP%; no network.
if(WIN32)
    add_executable(code_veronica_updater_tests EXCLUDE_FROM_ALL tests/test_updater.cpp cv_updater.cpp)
    target_compile_options(code_veronica_updater_tests PRIVATE /UNDEBUG)
endif()

if(WIN32)
    add_executable(code_veronica_menu_tests EXCLUDE_FROM_ALL tests/test_pc_menu.cpp ../../libs/input/pad_keyboard_filter.c)
    set_target_properties(code_veronica_menu_tests PROPERTIES OUTPUT_NAME "code_veronica_menu_tests_${CV_REGION_LC}")
    target_include_directories(code_veronica_menu_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include")
    target_compile_options(code_veronica_menu_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_menu_tests PRIVATE gdi32 user32 gdiplus)
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_menu_tests PRIVATE CV_REGION_JP=1)
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_menu_tests PRIVATE CV_REGION_US=1)
    endif()
endif()

if(WIN32)
    add_executable(code_veronica_srt_tests EXCLUDE_FROM_ALL
        tests/test_srt.cpp cv_srt.cpp cv_srt_data.cpp cv_srt_icons.cpp cv_srt_i18n.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc"
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
    target_compile_options(code_veronica_srt_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_srt_tests PRIVATE gdi32 user32 gdiplus ole32)
    set_target_properties(code_veronica_srt_tests PROPERTIES OUTPUT_NAME "cv_srt_tests_${CV_REGION_LC}")
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_srt_tests PRIVATE CV_REGION_JP=1)
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_srt_tests PRIVATE CV_REGION_US=1)
    endif()
endif()

# Optional tests of host map commands against isolated synthetic guest memory.
if(WIN32)
    add_executable(code_veronica_map_tests EXCLUDE_FROM_ALL tests/test_map_tools.cpp cv_items.cpp cv_srt_icons.cpp
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
    target_include_directories(code_veronica_map_tests PRIVATE "${RECOMP_DIR}")
    target_compile_options(code_veronica_map_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_map_tests PRIVATE user32 gdi32)
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_map_tests PRIVATE CV_REGION_JP=1)
        set_target_properties(code_veronica_map_tests PROPERTIES OUTPUT_NAME "code_veronica_map_tests_jp")
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_map_tests PRIVATE CV_REGION_US=1)
        set_target_properties(code_veronica_map_tests PROPERTIES OUTPUT_NAME "code_veronica_map_tests_us")
    endif()
endif()

if(WIN32)
    add_executable(code_veronica_fps_tests EXCLUDE_FROM_ALL tests/test_fps_experimental.cpp cv_fps_experimental.cpp)
    target_include_directories(code_veronica_fps_tests PRIVATE "${RECOMP_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/include")
    target_compile_options(code_veronica_fps_tests PRIVATE /UNDEBUG)
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_fps_tests PRIVATE CV_REGION_JP=1)
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_fps_tests PRIVATE CV_REGION_US=1)
    endif()
endif()

# CPU-only checks for render interpolation. No game assets or GPU required.
add_executable(code_veronica_pose_replay_tests EXCLUDE_FROM_ALL tests/test_pose_capture_replay.cpp)
target_include_directories(code_veronica_pose_replay_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
if(MSVC)
    target_compile_options(code_veronica_pose_replay_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_pose_replay_tests PRIVATE -UNDEBUG)
endif()
add_executable(code_veronica_pose_tests EXCLUDE_FROM_ALL tests/test_pose_interpolation.cpp)
target_include_directories(code_veronica_pose_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
if(MSVC)
    target_compile_options(code_veronica_pose_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_pose_tests PRIVATE -UNDEBUG)
endif()

# GPU regression for packed UNORM16 filtering at byte carry boundaries.
if(WIN32)
    add_executable(code_veronica_pose_gpu_tests EXCLUDE_FROM_ALL tests/test_pose_gpu.cpp
        "${PS3RECOMP_DIR}/libs/video/rsx_vertex_fetch.c")
    target_include_directories(code_veronica_pose_gpu_tests PRIVATE "${PS3RECOMP_DIR}/libs/video" "${PS3RECOMP_DIR}/include")
    target_compile_options(code_veronica_pose_gpu_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_pose_gpu_tests PRIVATE d3d11 d3dcompiler)
    add_executable(code_veronica_pose_blend_tests EXCLUDE_FROM_ALL tests/test_pose_blend_d3d12.cpp
        "${PS3RECOMP_DIR}/libs/video/rsx_dxc.cpp")
    target_include_directories(code_veronica_pose_blend_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_pose_blend_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_pose_blend_tests PRIVATE d3d12 dxgi d3dcompiler ole32)
    add_executable(code_veronica_shadow_filter_tests EXCLUDE_FROM_ALL
        "${PS3RECOMP_DIR}/libs/video/tests/test_packed16_filter.cpp")
    target_include_directories(code_veronica_shadow_filter_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_link_libraries(code_veronica_shadow_filter_tests PRIVATE d3d11 d3dcompiler)
endif()

# Shared menu look (embedded Cinzel / Barlow Semi Condensed fonts, style primitives, footer, input helpers)
# and the single owner of the modal state (F5/F6/F7/title box). Their pure decision logic has its own test.
if(WIN32)
    configure_file(cv_port_ui.rc.in "${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc" @ONLY)
    set(CV_PORT_UI_FONTS
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Cinzel-SemiBold.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Cinzel-Bold.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowSemiCondensed-Regular.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowSemiCondensed-Medium.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowSemiCondensed-SemiBold.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/BarlowSemiCondensed-Bold.ttf")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc" PROPERTIES OBJECT_DEPENDS "${CV_PORT_UI_FONTS}")
    target_sources(MyGameRecomp PRIVATE cv_port_ui.cpp cv_port_modal.cpp cv_cursor_fx.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc")
    add_executable(code_veronica_port_modal_tests EXCLUDE_FROM_ALL tests/test_port_modal.cpp)
    target_include_directories(code_veronica_port_modal_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(code_veronica_port_modal_tests PRIVATE /UNDEBUG)
endif()

# Return to the title (F2 / L1+L2+R1+R2+Start+Select): the box, its input and the game-thread carry-out. Pure rules and the controller
# gate have their own test; the box's drawing is checked (13 languages, input kinds, hover/pressed) and exported to PNG by the second one.
if(WIN32)
    target_sources(MyGameRecomp PRIVATE cv_title_return.cpp cv_title_return_ui.cpp)
    add_executable(code_veronica_title_return_tests EXCLUDE_FROM_ALL tests/test_title_return.cpp)
    target_include_directories(code_veronica_title_return_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(code_veronica_title_return_tests PRIVATE /UNDEBUG)
    add_executable(code_veronica_title_return_ui_tests EXCLUDE_FROM_ALL
        tests/test_title_return_ui.cpp cv_title_return_ui.cpp cv_port_ui.cpp cv_srt_i18n.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc" "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc"
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
    target_include_directories(code_veronica_title_return_ui_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(code_veronica_title_return_ui_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_title_return_ui_tests PRIVATE gdi32 user32 gdiplus ole32 dwmapi)
    set_target_properties(code_veronica_title_return_ui_tests PROPERTIES OUTPUT_NAME "cv_title_return_ui_tests_${CV_REGION_LC}")
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_title_return_ui_tests PRIVATE CV_REGION_JP=1)
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_title_return_ui_tests PRIVATE CV_REGION_US=1)
    endif()
endif()

# The F6 item menu's HD icons (assets/items-hd/item_XX.png, made by tools/extract_item_icons_hd.py): RCDATA ITEM_HD_XX.
if(WIN32)
    file(GLOB CV_ITEM_ICONS_HD CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/items-hd/item_*.png")
    set(_items_rc "")
    foreach(_f IN LISTS CV_ITEM_ICONS_HD)
        get_filename_component(_n "${_f}" NAME_WE)
        string(SUBSTRING "${_n}" 5 -1 _hex)
        string(TOUPPER "${_hex}" _hex)
        string(APPEND _items_rc "ITEM_HD_${_hex} RCDATA \"${_f}\"
")
    endforeach()
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/cv_item_icons.rc" "${_items_rc}")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cv_item_icons.rc" PROPERTIES OBJECT_DEPENDS "${CV_ITEM_ICONS_HD}")
    target_sources(MyGameRecomp PRIVATE cv_item_icons_hd.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_item_icons.rc")
endif()

# The F6 item menu: catalog, placement, the guest write and the drawing,
# against synthetic memory with this build's region addresses.
if(WIN32)
    add_executable(code_veronica_items_tests EXCLUDE_FROM_ALL
        tests/test_items.cpp cv_items.cpp cv_item_menu.cpp cv_srt_icons.cpp cv_srt_i18n.cpp
        cv_item_icons_hd.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_item_icons.rc"
        cv_port_ui.cpp cv_port_modal.cpp cv_archives_ui.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc"
        "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc"
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
    target_compile_options(code_veronica_items_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_items_tests PRIVATE gdi32 user32 gdiplus ole32 dwmapi)
    set_target_properties(code_veronica_items_tests PROPERTIES OUTPUT_NAME "cv_items_tests_${CV_REGION_LC}")
    if(CV_REGION_LC STREQUAL "jp")
        target_compile_definitions(code_veronica_items_tests PRIVATE CV_REGION_JP=1)
    elseif(CV_REGION_LC STREQUAL "us")
        target_compile_definitions(code_veronica_items_tests PRIVATE CV_REGION_US=1)
    endif()
endif()

# Isolated cheat state/store tests against each region's own addresses.
if(WIN32)
    foreach(cheat_region IN ITEMS eu jp us)
        add_executable(cv_cheats_tests_${cheat_region} EXCLUDE_FROM_ALL tests/test_cheats.cpp cv_cheats.cpp)
        target_compile_options(cv_cheats_tests_${cheat_region} PRIVATE /UNDEBUG)
        if(cheat_region STREQUAL "jp")
            target_compile_definitions(cv_cheats_tests_${cheat_region} PRIVATE CV_REGION_JP=1)
        elseif(cheat_region STREQUAL "us")
            target_compile_definitions(cv_cheats_tests_${cheat_region} PRIVATE CV_REGION_US=1)
        endif()
    endforeach()
    add_custom_target(code_veronica_cheat_tests DEPENDS cv_cheats_tests_eu cv_cheats_tests_jp cv_cheats_tests_us)
endif()

# Pause on focus loss: the decision (which windows count as the game's focus,
# entering and leaving the pause, the option off). No window or game needed.
add_executable(code_veronica_focus_pause_tests EXCLUDE_FROM_ALL tests/test_focus_pause.cpp)
target_include_directories(code_veronica_focus_pause_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_options(code_veronica_focus_pause_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_focus_pause_tests PRIVATE -UNDEBUG)
endif()

# Visual contact sheet using the exact keyboard renderer shipped by the game.
if(WIN32)
    add_executable(code_veronica_keycap_preview EXCLUDE_FROM_ALL tests/preview_keyboard_icons.cpp)
    target_link_libraries(code_veronica_keycap_preview PRIVATE gdiplus)
endif()

if(WIN32)
    add_executable(code_veronica_hd_button_tests EXCLUDE_FROM_ALL tests/test_hd_buttons.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc"
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
    target_compile_options(code_veronica_hd_button_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_hd_button_tests PRIVATE gdiplus ole32 user32 gdi32)
endif()

# Sampled frame timing: production query probe on D3D12 WARP, without game data.
if(WIN32)
    add_executable(code_veronica_frame_probe_tests EXCLUDE_FROM_ALL tests/test_frame_gpu_probe.cpp)
    target_include_directories(code_veronica_frame_probe_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_frame_probe_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_frame_probe_tests PRIVATE d3d12 dxgi dxguid)
endif()

# Offline archive extraction tests: no renderer, game process or inputs.
if(WIN32)
    add_executable(code_veronica_texture_export_tests EXCLUDE_FROM_ALL
        tests/test_texture_export.cpp tests/texture_export_stb.c cv_texture_export.cpp
        "${PS3RECOMP_DIR}/libs/filesystem/edat.c"
        "${PS3RECOMP_DIR}/libs/video/rsx_texture_pack.c"
        "${PS3RECOMP_DIR}/libs/video/rsx_texture_layout.c")
    target_include_directories(code_veronica_texture_export_tests PRIVATE "${PS3RECOMP_DIR}/include")
    target_compile_options(code_veronica_texture_export_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_texture_export_tests PRIVATE gdiplus ole32)
endif()

# Bounded FIFO event wake with real Windows synchronization, no game assets.
if(WIN32)
    add_executable(code_veronica_fifo_idle_tests EXCLUDE_FROM_ALL tests/test_fifo_idle.cpp)
    target_compile_options(code_veronica_fifo_idle_tests PRIVATE /UNDEBUG)
    target_include_directories(code_veronica_fifo_idle_tests PRIVATE "${PS3RECOMP_DIR}/runtime/platform")
endif()

# Production coherence registry regression, host wake edges stubbed only.
if(WIN32)
    add_executable(code_veronica_spu_coherence_tests EXCLUDE_FROM_ALL tests/test_spu_coherency_registry.c)
    target_compile_options(code_veronica_spu_coherence_tests PRIVATE /UNDEBUG)
endif()

# GPU compute interpolation: production six-pass shaders vs CPU on WARP and hardware.
if(WIN32)
    add_executable(code_veronica_pose_compute_tests EXCLUDE_FROM_ALL tests/test_pose_compute.cpp
        "${PS3RECOMP_DIR}/libs/video/rsx_dxc.cpp")
    target_include_directories(code_veronica_pose_compute_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_pose_compute_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_pose_compute_tests PRIVATE d3d12 dxgi dxguid d3dcompiler)
endif()

# Optional official analytical FSR 3.1.6. Native/disabled mode never loads it.
if(WIN32)
    set(CV_FSR31_DIR "${PS3RECOMP_DIR}/third_party/amd_fsr31")
    if(EXISTS "${CV_FSR31_DIR}/bin/amd_fidelityfx_framegeneration_dx12.dll")
        add_custom_command(TARGET MyGameRecomp POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CV_FSR31_DIR}/bin/amd_fidelityfx_framegeneration_dx12.dll"
                "$<TARGET_FILE_DIR:MyGameRecomp>/amd_fidelityfx_framegeneration_dx12.dll"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CV_FSR31_DIR}/LICENSE.md"
                "$<TARGET_FILE_DIR:MyGameRecomp>/AMD-FSR-LICENSE.md")
    endif()
    add_executable(code_veronica_motion_capture_tests EXCLUDE_FROM_ALL tests/test_motion_capture.c)
    target_include_directories(code_veronica_motion_capture_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_motion_capture_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_motion_capture_tests PRIVATE d3d12 dxgi dxguid user32)
    add_executable(code_veronica_fsr31_tests EXCLUDE_FROM_ALL tests/test_fsr31.cpp
        "${PS3RECOMP_DIR}/libs/video/rsx_fsr31.cpp" "${PS3RECOMP_DIR}/libs/video/rsx_dxc.cpp")
    target_include_directories(code_veronica_fsr31_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_fsr31_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_fsr31_tests PRIVATE d3d12 dxgi dxguid d3dcompiler user32)
    add_executable(code_veronica_fsr_guard_tests EXCLUDE_FROM_ALL tests/test_fsr_guard.cpp
        "${PS3RECOMP_DIR}/libs/video/rsx_dxc.cpp")
    target_include_directories(code_veronica_fsr_guard_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_fsr_guard_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_fsr_guard_tests PRIVATE d3d12 dxgi dxguid d3dcompiler user32)
    if(EXISTS "${CV_FSR31_DIR}/bin/amd_fidelityfx_framegeneration_dx12.dll")
        add_custom_command(TARGET code_veronica_fsr31_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CV_FSR31_DIR}/bin/amd_fidelityfx_framegeneration_dx12.dll"
                "$<TARGET_FILE_DIR:code_veronica_fsr31_tests>/amd_fidelityfx_framegeneration_dx12.dll")
    endif()
endif()

if(WIN32)
    add_executable(code_veronica_pose_compare_tests EXCLUDE_FROM_ALL tests/test_pose_compare.cpp)
    target_include_directories(code_veronica_pose_compare_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_pose_compare_tests PRIVATE /UNDEBUG -O2 -ffp-contract=off)
endif()


if(WIN32)
 add_executable(code_veronica_enhanced_tests EXCLUDE_FROM_ALL tests/test_enhanced_settings.cpp cv_enhanced_settings.cpp ../../libs/codec/audio_gain.c)
 target_compile_options(code_veronica_enhanced_tests PRIVATE /UNDEBUG)
 set_target_properties(code_veronica_enhanced_tests PROPERTIES OUTPUT_NAME "cv_enhanced_tests_${CV_REGION_LC}")
 if(CV_REGION_LC STREQUAL "jp")
  target_compile_definitions(code_veronica_enhanced_tests PRIVATE CV_REGION_JP=1)
 elseif(CV_REGION_LC STREQUAL "us")
  target_compile_definitions(code_veronica_enhanced_tests PRIVATE CV_REGION_US=1)
 endif()
endif()

if(WIN32)
 add_executable(code_veronica_audio_gain_tests EXCLUDE_FROM_ALL tests/test_enhanced_audio.c ../../libs/codec/audio_gain.c)
 target_include_directories(code_veronica_audio_gain_tests PRIVATE "${PS3RECOMP_DIR}/include" "${PS3RECOMP_DIR}/third_party/ffmpeg/include")
 target_compile_options(code_veronica_audio_gain_tests PRIVATE /UNDEBUG)
 set_target_properties(code_veronica_audio_gain_tests PROPERTIES OUTPUT_NAME "cv_audio_gain_tests_${CV_REGION_LC}")
endif()

# DDS parsing, asynchronous pack loading and production GPU upload on WARP.
if(WIN32)
    add_executable(code_veronica_texture_dds_tests EXCLUDE_FROM_ALL
        tests/test_texture_dds.cpp tests/texture_dds_gpu.c tests/texture_export_stb.c
        "${PS3RECOMP_DIR}/libs/video/rsx_texture_pack.c")
    target_include_directories(code_veronica_texture_dds_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_texture_dds_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_texture_dds_tests PRIVATE d3d12 dxgi dxguid d3dcompiler)
endif()

# Original PS3 language policy and the real system-parameter HLE, no game data.
add_executable(code_veronica_original_language_tests EXCLUDE_FROM_ALL
    tests/test_original_language.cpp "${PS3RECOMP_DIR}/libs/system/cellSysutil.c")
target_include_directories(code_veronica_original_language_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/include")
if(MSVC)
    target_compile_options(code_veronica_original_language_tests PRIVATE /UNDEBUG)
    target_compile_definitions(code_veronica_original_language_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(code_veronica_original_language_tests PRIVATE -UNDEBUG)
endif()

# Launcher cache path and recursive operations, exercised only on temporary fixtures.
if(WIN32)
    add_executable(code_veronica_launcher_cache_tests EXCLUDE_FROM_ALL tests/test_launcher_cache.cpp)
    target_include_directories(code_veronica_launcher_cache_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(code_veronica_launcher_cache_tests PRIVATE /UNDEBUG)
endif()

# Shadow-atlas regressions use synthetic resources on WARP, never game assets.
if(WIN32)
    add_executable(code_veronica_shadow_clear_tests EXCLUDE_FROM_ALL tests/test_shadow_clear.cpp)
    target_include_directories(code_veronica_shadow_clear_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_shadow_clear_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_shadow_clear_tests PRIVATE d3d12 dxgi dxguid)
    add_executable(code_veronica_shadow_cube_tests EXCLUDE_FROM_ALL tests/test_shadow_cube_stride.cpp)
    target_include_directories(code_veronica_shadow_cube_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_shadow_cube_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_shadow_cube_tests PRIVATE d3d11 d3dcompiler dxguid)
endif()

# Portable D3D12 placement, tested on WARP and hardware without game assets.
if(WIN32)
    add_executable(code_veronica_texture_alignment_tests EXCLUDE_FROM_ALL tests/test_texture_upload_alignment.cpp)
    target_include_directories(code_veronica_texture_alignment_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
    target_compile_options(code_veronica_texture_alignment_tests PRIVATE /UNDEBUG)
    target_link_libraries(code_veronica_texture_alignment_tests PRIVATE d3d12 dxgi dxguid)
endif()

# Film-grain preference regressions: VFS scope/startup latch and the menu used
# by character-enabled distributions. These do not launch a game or GPU.
if(WIN32)
 add_executable(code_veronica_film_filter_tests EXCLUDE_FROM_ALL tests/test_film_filter.cpp ../../libs/filesystem/vfs_overlay.c)
 target_compile_options(code_veronica_film_filter_tests PRIVATE /UNDEBUG)
 add_executable(code_veronica_appearance_settings_tests EXCLUDE_FROM_ALL tests/test_appearance_settings.cpp ../../libs/input/pad_keyboard_filter.c)
 set_target_properties(code_veronica_film_filter_tests code_veronica_appearance_settings_tests PROPERTIES CXX_STANDARD 20)
 target_include_directories(code_veronica_appearance_settings_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/libs/video")
 target_compile_options(code_veronica_appearance_settings_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_appearance_settings_tests PRIVATE gdi32 user32 gdiplus)
 if(CV_REGION_LC STREQUAL "jp")
  target_compile_definitions(code_veronica_appearance_settings_tests PRIVATE CV_REGION_JP=1)
 elseif(CV_REGION_LC STREQUAL "us")
  target_compile_definitions(code_veronica_appearance_settings_tests PRIVATE CV_REGION_US=1)
 endif()
endif()

# Lightweight startup/failure reporting tests. The --crash case is deliberately
# run by the support test script, not automatically while launching the game.
if(WIN32)
 add_executable(code_veronica_support_log_tests EXCLUDE_FROM_ALL tests/test_support_log.cpp)
 set_target_properties(code_veronica_support_log_tests PROPERTIES CXX_STANDARD 20)
 target_compile_options(code_veronica_support_log_tests PRIVATE /UNDEBUG)
 add_executable(code_veronica_support_gpu_tests EXCLUDE_FROM_ALL tests/test_support_gpu.c)
 target_link_libraries(code_veronica_support_gpu_tests PRIVATE d3d12 dxgi dxguid)
endif()

if(WIN32)
 target_link_libraries(MyGameRecomp PRIVATE xmllite)
endif()

if(WIN32)
 add_executable(code_veronica_trophy_tests EXCLUDE_FROM_ALL tests/test_trophies.cpp tests/test_trophy_guest.c)
 target_include_directories(code_veronica_trophy_tests PRIVATE "${PS3RECOMP_DIR}/include")
 target_compile_options(code_veronica_trophy_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_trophy_tests PRIVATE xmllite ole32)
endif()

if(WIN32)
 # First-start shader screen: Code: Veronica art and a Resident Evil style font, embedded.
 configure_file(cv_loading_screen.rc.in "${CMAKE_CURRENT_BINARY_DIR}/cv_loading_screen.rc" @ONLY)
 target_sources(MyGameRecomp PRIVATE cv_loading_screen.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_loading_screen.rc")
 set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cv_loading_screen.rc" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/loading/fundo.jpg;${CMAKE_CURRENT_SOURCE_DIR}/assets/loading/fonte-re.ttf")
endif()

if(WIN32)
 configure_file(cv_trophy_sound.rc.in "${CMAKE_CURRENT_BINARY_DIR}/cv_trophy_sound.rc" @ONLY)
 target_sources(MyGameRecomp PRIVATE cv_trophy_popup.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_trophy_sound.rc")
 set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cv_trophy_sound.rc" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/trophy/Trofeu.wav")
endif()

if(WIN32)
 # The card draws with the port's embedded fonts (cv_port_ui) and the launcher's language fallbacks (cv_srt_i18n).
 add_executable(code_veronica_trophy_popup_tests EXCLUDE_FROM_ALL tests/test_trophy_popup.cpp tests/test_trophy_guest.c
  cv_port_ui.cpp cv_srt_i18n.cpp "${CMAKE_CURRENT_BINARY_DIR}/cv_trophy_sound.rc"
  "${CMAKE_CURRENT_BINARY_DIR}/cv_port_ui.rc" "${CMAKE_CURRENT_BINARY_DIR}/launcher_art.rc" "${PS3RECOMP_DIR}/libs/filesystem/edat.c")
 target_include_directories(code_veronica_trophy_popup_tests PRIVATE "${PS3RECOMP_DIR}/include")
 target_compile_options(code_veronica_trophy_popup_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_trophy_popup_tests PRIVATE xmllite ole32 gdiplus winmm gdi32 user32 dwmapi)
 add_executable(code_veronica_trophy_popup_gpu_tests EXCLUDE_FROM_ALL tests/test_trophy_popup_gpu.c)
 target_compile_options(code_veronica_trophy_popup_gpu_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_trophy_popup_gpu_tests PRIVATE d3d12 dxgi dxguid)
endif()

# Offline verification of localization patches against the user's game files.
if(WIN32)
 add_executable(code_veronica_translation_patch_tests EXCLUDE_FROM_ALL tests/test_translation_patch.cpp)
 set_target_properties(code_veronica_translation_patch_tests PROPERTIES CXX_STANDARD 20)
 target_compile_options(code_veronica_translation_patch_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_translation_patch_tests PRIVATE bcrypt)
endif()

# HUD artwork is independent of the original inventory/SRT atlas.
add_custom_command(TARGET MyGameRecomp POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/hud-weapons" "$<TARGET_FILE_DIR:MyGameRecomp>/assets/hud-weapons")

# PT-BR translation: the launcher reads it from assets/ beside bin/, where the
# release package puts localization/ (tools/empacotar_release.py). Mirror that
# for a build run in place, so the Portuguese text works without packaging.
add_custom_command(TARGET MyGameRecomp POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/localization" "$<TARGET_FILE_DIR:MyGameRecomp>/../assets")

# Pipelines recorded in earlier play sessions (tools/merge_pipeline_lists.py).
# The renderer preloads them at the first start, so effects seen for the first
# time (a shot in a new room) do not skip a draw while their shaders compile.
add_custom_command(TARGET MyGameRecomp POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/shader-seed" "$<TARGET_FILE_DIR:MyGameRecomp>/../assets/shader-seed")

# Regression for the HUD/inventory Caution mismatch, independent of a game dump.
add_executable(code_veronica_hud_health_tests EXCLUDE_FROM_ALL tests/test_hud_health.cpp)
target_include_directories(code_veronica_hud_health_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
if(MSVC)
 target_compile_options(code_veronica_hud_health_tests PRIVATE /UNDEBUG)
endif()


add_executable(code_veronica_smooth_animation_tests EXCLUDE_FROM_ALL tests/test_smooth_animation.cpp)
target_include_directories(code_veronica_smooth_animation_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include")
if(MSVC)
    target_compile_options(code_veronica_smooth_animation_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_smooth_animation_tests PRIVATE -UNDEBUG)
endif()

add_executable(code_veronica_startup_notices_tests EXCLUDE_FROM_ALL tests/test_startup_notices.cpp)
target_include_directories(code_veronica_startup_notices_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include")
if(MSVC)
    target_compile_options(code_veronica_startup_notices_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_startup_notices_tests PRIVATE -UNDEBUG)
endif()

# Loaded rounds and matching carried reserve, independent of a game dump.
add_executable(code_veronica_hud_ammo_tests EXCLUDE_FROM_ALL tests/test_hud_ammo.cpp)
target_include_directories(code_veronica_hud_ammo_tests PRIVATE "${PS3RECOMP_DIR}/libs/video")
if(MSVC)
 target_compile_options(code_veronica_hud_ammo_tests PRIVATE /UNDEBUG)
endif()

# Original timer conditions with frame-rate-independent elapsed time.
add_executable(code_veronica_play_time_tests EXCLUDE_FROM_ALL tests/test_play_time.cpp cv_play_time.cpp)
target_include_directories(code_veronica_play_time_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include")
if(MSVC)
    target_compile_options(code_veronica_play_time_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(code_veronica_play_time_tests PRIVATE -UNDEBUG)
endif()

# Local inventory sprite interpolation regression, separate from production UI.
if(WIN32)
    add_executable(code_veronica_inventory_ui_tests EXCLUDE_FROM_ALL tests/test_inventory_ui.cpp)
    target_compile_features(code_veronica_inventory_ui_tests PRIVATE cxx_std_17)
    target_compile_options(code_veronica_inventory_ui_tests PRIVATE /UNDEBUG)
endif()

# Local source-identity hook for inventory UI interpolation.
target_sources(MyGameRecomp PRIVATE cv_inventory_ui_origin.cpp)

if(WIN32)
 add_executable(code_veronica_appearance_menu_tests EXCLUDE_FROM_ALL tests/test_appearance_menu.cpp ../../libs/input/pad_keyboard_filter.c)
 target_include_directories(code_veronica_appearance_menu_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include" "${PS3RECOMP_DIR}/libs/video")
 target_compile_options(code_veronica_appearance_menu_tests PRIVATE /UNDEBUG)
 target_link_libraries(code_veronica_appearance_menu_tests PRIVATE gdi32 user32 gdiplus)
endif()

if(WIN32)
 add_executable(code_veronica_preview_quality_tests EXCLUDE_FROM_ALL tests/test_preview_quality.cpp tests/reference_preview_quality.cpp cv_appearance_preview.cpp cv_appearance_assets.cpp cv_appearance_mesh.cpp)
 target_include_directories(code_veronica_preview_quality_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/libs/video" "${PS3RECOMP_DIR}/libs/codec")
 target_compile_options(code_veronica_preview_quality_tests PRIVATE /UNDEBUG)
endif()

# Run the same interpolation regression against each independently mapped region.
foreach(test code_veronica_startup_notices_tests code_veronica_smooth_animation_tests code_veronica_inventory_ui_tests code_veronica_play_time_tests code_veronica_appearance_menu_tests)
 if(CV_REGION_LC STREQUAL "us")
  target_compile_definitions(${test} PRIVATE CV_REGION_US=1)
 elseif(CV_REGION_LC STREQUAL "jp")
  target_compile_definitions(${test} PRIVATE CV_REGION_JP=1)
 endif()
endforeach()

add_executable(code_veronica_native_language_overlay_tests EXCLUDE_FROM_ALL tests/test_native_language_overlay.cpp)
target_compile_options(code_veronica_native_language_overlay_tests PRIVATE /UNDEBUG)

target_sources(MyGameRecomp PRIVATE cv_native_language.cpp)

add_executable(code_veronica_native_language_tests EXCLUDE_FROM_ALL tests/test_native_language.cpp cv_native_language.cpp cv_appearance_assets.cpp cv_appearance_prepare.cpp)
target_include_directories(code_veronica_native_language_tests PRIVATE "${PS3RECOMP_DIR}/libs/codec")
target_compile_options(code_veronica_native_language_tests PRIVATE /UNDEBUG)
target_link_libraries(code_veronica_native_language_tests PRIVATE cv_appearance_zlib)

add_executable(code_veronica_fps_input_tests EXCLUDE_FROM_ALL tests/test_fps_input.cpp)
target_compile_options(code_veronica_fps_input_tests PRIVATE /UNDEBUG)
if(CV_REGION_LC STREQUAL "us")
 target_compile_definitions(code_veronica_fps_input_tests PRIVATE CV_REGION_US=1)
elseif(CV_REGION_LC STREQUAL "jp")
 target_compile_definitions(code_veronica_fps_input_tests PRIVATE CV_REGION_JP=1)
endif()

if(WIN32)
 add_executable(code_veronica_inventory_origin_hook_tests EXCLUDE_FROM_ALL tests/test_inventory_origin_hook.cpp)
 target_include_directories(code_veronica_inventory_origin_hook_tests PRIVATE "${RECOMP_DIR}" "${PS3RECOMP_DIR}/include")
 target_compile_options(code_veronica_inventory_origin_hook_tests PRIVATE /UNDEBUG)
 if(CV_REGION_LC STREQUAL "us")
  target_compile_definitions(code_veronica_inventory_origin_hook_tests PRIVATE CV_REGION_US=1)
 elseif(CV_REGION_LC STREQUAL "jp")
  target_compile_definitions(code_veronica_inventory_origin_hook_tests PRIVATE CV_REGION_JP=1)
 endif()
endif()

if(WIN32)
 add_executable(code_veronica_update_package_selection_tests EXCLUDE_FROM_ALL tests/test_update_package_selection.cpp cv_updater.cpp)
 target_compile_options(code_veronica_update_package_selection_tests PRIVATE /UNDEBUG)
endif()
