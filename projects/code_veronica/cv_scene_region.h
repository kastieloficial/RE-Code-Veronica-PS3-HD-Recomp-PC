#pragma once
#include <cstdint>
// Addresses independently checked against each original EBOOT.elf.
// See docs/region-smoothing-map.json for matching native references.
#if defined(CV_REGION_JP)
inline constexpr uint32_t CV_SCENE_SYSTEM=0x00A79C34;
inline constexpr uint32_t CV_SCENE_CONFIG=0x00A79C38;
inline constexpr uint32_t CV_SCENE_ACTOR=0x00A79C3C;
inline constexpr uint32_t CV_SCENE_RENDER=0x00A73CD0;
inline constexpr uint32_t CV_SCENE_CAMERA_MANAGER=0x00AEB870;
inline constexpr uint32_t CV_SCENE_ROOM_MANAGER=0x00AEBD9C;
inline constexpr uint32_t CV_SCENE_CAMERA=0x00BAE108;
inline constexpr uint32_t CV_SCENE_VIEW_MATRIX=0x00CA7090;
inline constexpr uint32_t CV_SCENE_INVENTORY=0x00CA8920;
inline constexpr uint32_t CV_SCENE_CONTROLLER_VTABLE=0x008FBF20;
inline constexpr uint32_t CV_SCENE_MESH_VTABLE=0x008EE620;
inline constexpr uint32_t CV_SCENE_SPRITE_VTABLE=0x008EE378;
inline constexpr uint32_t CV_SCENE_CONTROLLER=0x00AB78C8;
inline constexpr uint32_t CV_SCENE_PSN=0x00AE9420;
inline constexpr uint32_t CV_SCENE_STARTUP=0x00AE9444;
inline constexpr uint32_t CV_SCENE_PSN_MODE=0x00BAE713;
#define CV_SCENE_FN_000155D0 func_000155D0
#define CV_SCENE_FN_00034478 func_00034020
#define CV_SCENE_FN_CAMERA_ORIGINAL cv_original_00034020
#define CV_SCENE_FN_00146BE0 func_00146110
#define CV_SCENE_FN_00158620 func_00157A58
#define CV_SCENE_FN_SCOPE func_00190238
// Cutscene black bars: drawn after the scene while system+0x2A644 (their
// opacity, eased each tick by the routine before it) is above zero. The
// game calls it with r31 holding the base its globals are read from.
#define CV_SCENE_FN_LETTERBOX func_0018FFA8
#define CV_SCENE_FN_FADE      func_0018FBA0
// Self-destruct countdown and Battle Game clock: the logic tick draws the
// digits with these (the same as the tick routine that counts down: flag
// 0x15D at system+0x1A0 hides them, the scale is a float at the address).
#define CV_SCENE_FN_TIMER_HIDDEN func_00145F5C
#define CV_SCENE_FN_TIMER_DIGITS func_00161C80
#define CV_SCENE_FN_TIMER_DIGITS_ORIGINAL cv_original_00161C80
inline constexpr uint32_t CV_SCENE_TIMER_SCALE=0x001B135Cu;
inline constexpr uint32_t CV_SCENE_LETTERBOX_BASE=0x00A80000u;
#define CV_SCENE_FN_SIN func_001CC260
#define CV_SCENE_FN_MES_WIDTH func_00160300
#define CV_SCENE_FN_DISP_FONT func_00161900
// Message/subtitle text (cv_message_replay.h): one glyph draw (r3 -> {x,y},
// r4 code, r5 style, f1 depth) and the message routine (EU 001611C8).
#define CV_SCENE_FN_GLYPH func_0015FF00
#define CV_SCENE_FN_GLYPH_ORIGINAL cv_original_0015FF00
#define CV_SCENE_FN_MESSAGE func_00160494
#define CV_SCENE_FN_MESSAGE_ORIGINAL cv_original_00160494
#define CV_SCENE_FN_MESSAGE_ALT func_001604A0
#define CV_SCENE_FN_MESSAGE_ALT_ORIGINAL cv_original_001604A0
inline constexpr uint32_t CV_SCENE_GLYPH_SCALE=0x00BB31CC;
// Door animation (cv_door_trace.h): per-tick door step (EU 0003BC10) and its
// struct (EU 0x00CB75F0): +0x10 frame, +0x58 camera position, +0x70 angles,
// +0xC4 door model.
#define CV_SCENE_FN_DOOR_TICK func_0003B7B8
#define CV_SCENE_FN_DOOR_TICK_ORIGINAL cv_original_0003B7B8
inline constexpr uint32_t CV_SCENE_DOOR=0x00CA7370;
// The door step's own drawing (JP 0003BAA8..0003BBE8), repeated on rebuilt
// frames by cv_door_interpolation.h: draw flags, matrix push, door camera,
// HD camera copy, light, model tree, lighting, pop.
#define CV_SCENE_FN_DRAW_FLAGS_HI func_00014240
#define CV_SCENE_FN_DRAW_FLAGS_LO func_0001425C
#define CV_SCENE_FN_DRAW_FLAGS_END func_00014278
#define CV_SCENE_FN_MTX_PUSH func_001CCB40
#define CV_SCENE_FN_MTX_IDENTITY func_001CCC0C
#define CV_SCENE_FN_MTX_ROT_X func_001CCF24
#define CV_SCENE_FN_MTX_ROT_Y func_001CD000
#define CV_SCENE_FN_MTX_ROT_Z func_001CD0E8
#define CV_SCENE_FN_MTX_TRANSLATE func_001CCE18
#define CV_SCENE_FN_MTX_SET_VIEW func_001D0284
#define CV_SCENE_FN_DOOR_HD_CAMERA func_001BD220
#define CV_SCENE_FN_DOOR_LIGHT func_001CE990
#define CV_SCENE_FN_DOOR_RENDER_STATE func_001CED28
#define CV_SCENE_FN_MODEL_TREE func_001D0A74
#define CV_SCENE_FN_DOOR_LIGHTING func_001BD148
#define CV_SCENE_FN_MTX_POP func_001CCBC4
inline constexpr uint32_t CV_SCENE_DOOR_STATE_A=0x00AAEB74;   /* 0xAB0000-0x148C = 0xD */
inline constexpr uint32_t CV_SCENE_DOOR_STATE_B=0x00ADCC18;   /* 0xAE0000-0x33E8 = 0x1000 */
inline constexpr uint32_t CV_SCENE_DOOR_LIGHT_CONST=0x0003B7A8;   /* f1 = [0x40000-18520+8] */
inline constexpr uint32_t CV_SCENE_PREPARE_CUT=0x001F2FB0;
inline constexpr uint32_t CV_SCENE_HD_UPDATE=0x0022AA28;
#define CV_SCENE_FN_001F4C40 func_001F2FB0
#define CV_SCENE_FN_0022B9F0 func_0022A310
#define CV_SCENE_FN_0022C108 func_0022AA28
#define CV_SCENE_FN_TIMER func_001CE5DC
#define CV_SCENE_FN_NOTICE func_001E3BBC
#define CV_SCENE_OG_NOTICE cv_original_001E3BBC
#define CV_SCENE_FN_PSN_DIALOG func_0020F264
#define CV_SCENE_OG_PSN_DIALOG cv_original_0020F264
#define CV_SCENE_FN_PANE_READY func_001EE7EC
#define CV_SCENE_FN_PSN_CLEANUP func_00269A90
inline constexpr uint32_t CV_TERMINAL_MAIN_ADDR=0x0019BD08;
#define CV_TERMINAL_MAIN_FN func_0019BD08
#elif defined(CV_REGION_US)
inline constexpr uint32_t CV_SCENE_SYSTEM=0x00A79BD0;
inline constexpr uint32_t CV_SCENE_CONFIG=0x00A79BD4;
inline constexpr uint32_t CV_SCENE_ACTOR=0x00A79BD8;
inline constexpr uint32_t CV_SCENE_RENDER=0x00A73CD0;
inline constexpr uint32_t CV_SCENE_CAMERA_MANAGER=0x00AEB7F0;
inline constexpr uint32_t CV_SCENE_ROOM_MANAGER=0x00AEBD1C;
inline constexpr uint32_t CV_SCENE_CAMERA=0x00BAE088;
inline constexpr uint32_t CV_SCENE_VIEW_MATRIX=0x00CA7010;
inline constexpr uint32_t CV_SCENE_INVENTORY=0x00CA88A0;
inline constexpr uint32_t CV_SCENE_CONTROLLER_VTABLE=0x008FB670;
inline constexpr uint32_t CV_SCENE_MESH_VTABLE=0x008EDD70;
inline constexpr uint32_t CV_SCENE_SPRITE_VTABLE=0x008EDAC8;
inline constexpr uint32_t CV_SCENE_CONTROLLER=0x00AB7808;
inline constexpr uint32_t CV_SCENE_PSN=0x00AE93A0;
inline constexpr uint32_t CV_SCENE_STARTUP=0x00AE93C4;
inline constexpr uint32_t CV_SCENE_PSN_MODE=0x00BAE693;
#define CV_SCENE_FN_000155D0 func_000155D0
#define CV_SCENE_FN_00034478 func_00034078
#define CV_SCENE_FN_CAMERA_ORIGINAL cv_original_00034078
#define CV_SCENE_FN_00146BE0 func_00145EE8
#define CV_SCENE_FN_00158620 func_00157830
#define CV_SCENE_FN_SCOPE func_001902A0
// Cutscene black bars: drawn after the scene while system+0x2A644 (their
// opacity, eased each tick by the routine before it) is above zero. The
// game calls it with r31 holding the base its globals are read from.
#define CV_SCENE_FN_LETTERBOX func_00190010
#define CV_SCENE_FN_FADE      func_0018FC08
// Self-destruct countdown and Battle Game clock: the logic tick draws the
// digits with these (the same as the tick routine that counts down: flag
// 0x15D at system+0x1A0 hides them, the scale is a float at the address).
#define CV_SCENE_FN_TIMER_HIDDEN func_00145D34
#define CV_SCENE_FN_TIMER_DIGITS func_00161BD0
#define CV_SCENE_FN_TIMER_DIGITS_ORIGINAL cv_original_00161BD0
inline constexpr uint32_t CV_SCENE_TIMER_SCALE=0x001B12B4u;
inline constexpr uint32_t CV_SCENE_LETTERBOX_BASE=0x00A80000u;
#define CV_SCENE_FN_SIN func_001CC0E0
#define CV_SCENE_FN_MES_WIDTH func_00160050
#define CV_SCENE_FN_DISP_FONT func_001617D0
// Subtitles and doors at 60 FPS: same routines as JP (bodies matched call by call).
#define CV_SCENE_FN_GLYPH func_0015FBB0
#define CV_SCENE_FN_GLYPH_ORIGINAL cv_original_0015FBB0
#define CV_SCENE_FN_MESSAGE func_001601EC
#define CV_SCENE_FN_MESSAGE_ORIGINAL cv_original_001601EC
#define CV_SCENE_FN_MESSAGE_ALT func_001601F8
#define CV_SCENE_FN_MESSAGE_ALT_ORIGINAL cv_original_001601F8
inline constexpr uint32_t CV_SCENE_GLYPH_SCALE=0x00BB314C;
#define CV_SCENE_FN_DOOR_TICK func_0003B810
#define CV_SCENE_FN_DOOR_TICK_ORIGINAL cv_original_0003B810
inline constexpr uint32_t CV_SCENE_DOOR=0x00CA72F0;
#define CV_SCENE_FN_DRAW_FLAGS_HI func_00014240
#define CV_SCENE_FN_DRAW_FLAGS_LO func_0001425C
#define CV_SCENE_FN_DRAW_FLAGS_END func_00014278
#define CV_SCENE_FN_MTX_PUSH func_001CC9C0
#define CV_SCENE_FN_MTX_IDENTITY func_001CCA8C
#define CV_SCENE_FN_MTX_ROT_X func_001CCDA4
#define CV_SCENE_FN_MTX_ROT_Y func_001CCE80
#define CV_SCENE_FN_MTX_ROT_Z func_001CCF68
#define CV_SCENE_FN_MTX_TRANSLATE func_001CCC98
#define CV_SCENE_FN_MTX_SET_VIEW func_001D0104
#define CV_SCENE_FN_DOOR_HD_CAMERA func_001BD170
#define CV_SCENE_FN_DOOR_LIGHT func_001CE810
#define CV_SCENE_FN_DOOR_RENDER_STATE func_001CEBA8
#define CV_SCENE_FN_MODEL_TREE func_001D08F4
#define CV_SCENE_FN_DOOR_LIGHTING func_001BD098
#define CV_SCENE_FN_MTX_POP func_001CCA44
inline constexpr uint32_t CV_SCENE_DOOR_STATE_A=0x00AAEAB8;   /* 0xAB0000-0x1548 */
inline constexpr uint32_t CV_SCENE_DOOR_STATE_B=0x00ADCB98;   /* 0xAE0000-0x3468 */
inline constexpr uint32_t CV_SCENE_DOOR_LIGHT_CONST=0x0003B800;   /* 0x40000-18432 */
inline constexpr uint32_t CV_SCENE_PREPARE_CUT=0x001F2CA0;
inline constexpr uint32_t CV_SCENE_HD_UPDATE=0x0022A138;
#define CV_SCENE_FN_001F4C40 func_001F2CA0
#define CV_SCENE_FN_0022B9F0 func_00229A20
#define CV_SCENE_FN_0022C108 func_0022A138
#define CV_SCENE_FN_TIMER func_001CE45C
#define CV_SCENE_FN_NOTICE func_001E395C
#define CV_SCENE_OG_NOTICE cv_original_001E395C
#define CV_SCENE_FN_PSN_DIALOG func_0020E974
#define CV_SCENE_OG_PSN_DIALOG cv_original_0020E974
#define CV_SCENE_FN_PANE_READY func_001EE4DC
#define CV_SCENE_FN_PSN_CLEANUP func_002691A0
inline constexpr uint32_t CV_TERMINAL_MAIN_ADDR=0x0019BC60;
#define CV_TERMINAL_MAIN_FN func_0019BC60
#else
inline constexpr uint32_t CV_SCENE_SYSTEM=0x00A89BD0;
inline constexpr uint32_t CV_SCENE_CONFIG=0x00A89BD4;
inline constexpr uint32_t CV_SCENE_ACTOR=0x00A89BD8;
inline constexpr uint32_t CV_SCENE_RENDER=0x00A83CD0;
inline constexpr uint32_t CV_SCENE_CAMERA_MANAGER=0x00AFBAF0;
inline constexpr uint32_t CV_SCENE_ROOM_MANAGER=0x00AFC01C;
inline constexpr uint32_t CV_SCENE_CAMERA=0x00BBE388;
inline constexpr uint32_t CV_SCENE_VIEW_MATRIX=0x00CB7310;
inline constexpr uint32_t CV_SCENE_INVENTORY=0x00CB8BA0;
inline constexpr uint32_t CV_SCENE_CONTROLLER_VTABLE=0x008FE020;
inline constexpr uint32_t CV_SCENE_MESH_VTABLE=0x008F0720;
inline constexpr uint32_t CV_SCENE_SPRITE_VTABLE=0x008F0478;
inline constexpr uint32_t CV_SCENE_CONTROLLER=0x00AC7B58;
inline constexpr uint32_t CV_SCENE_PSN=0x00AF96A0;
inline constexpr uint32_t CV_SCENE_STARTUP=0x00AF96C4;
inline constexpr uint32_t CV_SCENE_PSN_MODE=0x00BBE993;
#define CV_SCENE_FN_000155D0 func_000155D0
#define CV_SCENE_FN_00034478 func_00034478
#define CV_SCENE_FN_CAMERA_ORIGINAL cv_original_00034478
#define CV_SCENE_FN_00146BE0 func_00146BE0
#define CV_SCENE_FN_00158620 func_00158620
#define CV_SCENE_FN_SCOPE func_00191C38
// Cutscene black bars: drawn after the scene while system+0x2A644 (their
// opacity, eased each tick by the routine before it) is above zero. The
// game calls it with r31 holding the base its globals are read from.
#define CV_SCENE_FN_LETTERBOX func_001919A8
#define CV_SCENE_FN_FADE      func_001915A0
// Self-destruct countdown and Battle Game clock: the logic tick draws the
// digits with these (the same as the tick routine that counts down: flag
// 0x15D at system+0x1A0 hides them, the scale is a float at the address).
#define CV_SCENE_FN_TIMER_HIDDEN func_00146A2C
#define CV_SCENE_FN_TIMER_DIGITS func_00162F28
#define CV_SCENE_FN_TIMER_DIGITS_ORIGINAL cv_original_00162F28
inline constexpr uint32_t CV_SCENE_TIMER_SCALE=0x001B2D24u;
inline constexpr uint32_t CV_SCENE_LETTERBOX_BASE=0x00A90000u;
#define CV_SCENE_FN_SIN func_001CDF00
#define CV_SCENE_FN_MES_WIDTH func_00160F90
#define CV_SCENE_FN_DISP_FONT func_00162AB8
// Subtitles and doors at 60 FPS: same routines as JP (bodies matched call by call).
#define CV_SCENE_FN_GLYPH func_00160A18
#define CV_SCENE_FN_GLYPH_ORIGINAL cv_original_00160A18
#define CV_SCENE_FN_MESSAGE func_001611BC
#define CV_SCENE_FN_MESSAGE_ORIGINAL cv_original_001611BC
#define CV_SCENE_FN_MESSAGE_ALT func_001611C8
#define CV_SCENE_FN_MESSAGE_ALT_ORIGINAL cv_original_001611C8
inline constexpr uint32_t CV_SCENE_GLYPH_SCALE=0x00BC344C;
#define CV_SCENE_FN_DOOR_TICK func_0003BC10
#define CV_SCENE_FN_DOOR_TICK_ORIGINAL cv_original_0003BC10
inline constexpr uint32_t CV_SCENE_DOOR=0x00CB75F0;
#define CV_SCENE_FN_DRAW_FLAGS_HI func_00014240
#define CV_SCENE_FN_DRAW_FLAGS_LO func_0001425C
#define CV_SCENE_FN_DRAW_FLAGS_END func_00014278
#define CV_SCENE_FN_MTX_PUSH func_001CE7E0
#define CV_SCENE_FN_MTX_IDENTITY func_001CE8AC
#define CV_SCENE_FN_MTX_ROT_X func_001CEBC4
#define CV_SCENE_FN_MTX_ROT_Y func_001CECA0
#define CV_SCENE_FN_MTX_ROT_Z func_001CED88
#define CV_SCENE_FN_MTX_TRANSLATE func_001CEAB8
#define CV_SCENE_FN_MTX_SET_VIEW func_001D1F24
#define CV_SCENE_FN_DOOR_HD_CAMERA func_001BEBF0
#define CV_SCENE_FN_DOOR_LIGHT func_001D0630
#define CV_SCENE_FN_DOOR_RENDER_STATE func_001D09C8
#define CV_SCENE_FN_MODEL_TREE func_001D2714
#define CV_SCENE_FN_DOOR_LIGHTING func_001BEB18
#define CV_SCENE_FN_MTX_POP func_001CE864
inline constexpr uint32_t CV_SCENE_DOOR_STATE_A=0x00ABEE04;   /* 0xAC0000-0x11FC */
inline constexpr uint32_t CV_SCENE_DOOR_STATE_B=0x00AECE98;   /* 0xAF0000-0x3168 */
inline constexpr uint32_t CV_SCENE_DOOR_LIGHT_CONST=0x0003BC00;   /* 0x40000-17408 */
inline constexpr uint32_t CV_SCENE_PREPARE_CUT=0x001F4C40;
inline constexpr uint32_t CV_SCENE_HD_UPDATE=0x0022C108;
#define CV_SCENE_FN_001F4C40 func_001F4C40
#define CV_SCENE_FN_0022B9F0 func_0022B9F0
#define CV_SCENE_FN_0022C108 func_0022C108
#define CV_SCENE_FN_TIMER func_001D027C
#define CV_SCENE_FN_NOTICE func_001E58FC
#define CV_SCENE_OG_NOTICE cv_original_001E58FC
#define CV_SCENE_FN_PSN_DIALOG func_00210914
#define CV_SCENE_OG_PSN_DIALOG cv_original_00210914
#define CV_SCENE_FN_PANE_READY func_001F047C
#define CV_SCENE_FN_PSN_CLEANUP func_0026B170
inline constexpr uint32_t CV_TERMINAL_MAIN_ADDR=0x0019D6B8;
#define CV_TERMINAL_MAIN_FN func_0019D6B8
#endif
