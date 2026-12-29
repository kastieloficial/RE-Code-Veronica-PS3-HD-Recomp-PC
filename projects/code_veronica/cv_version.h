/* cv_version.h -- the guest addresses this port's own code relies on, for each
 * version of the game it is built against (EU, JP and US).
 *
 * The port is built once per version: the lift (src/recomp, src/recomp_jp)
 * is that version's own EBOOT, and CMake defines CV_REGION_JP for the
 * Japanese one (build-release-jp.cmd). Everything else -- the runtime, the
 * video backend, the launcher -- is the same code.
 *
 * The Japanese EBOOT (NPJB00135, BIOHAZARD CODE: Veronica Kanzenban) has the
 * same 17,045 functions in the same order as the European one (NPEB00553);
 * 17,006 are the same size. Each address below was found in the Japanese
 * EBOOT by matching the code around the European one with branch offsets and
 * immediates masked, and checked by comparing the functions word by word:
 * the hooked functions differ only in the address constants they load.
 * The data block they use moved by -0x10280 (0xBBE8F8 -> 0xBAE678,
 * 0xBC3370 -> 0xBB30F0, 0xAD33DC -> 0xAC315C).
 *
 * US NPUB30467: independently lifted, TOC 0xA7AE70, menu/title data
 * moved by -0x10300 from EU. Hook instructions were matched and checked
 * against the supplied SHA-1 93d060e5019d877df39cd091c28efff920b98e49.
 */
#pragma once

#if defined(CV_REGION_JP)
#define CV_TITLE_ID        "NPJB00135"
/* Engine frame pacing: uses real time and emits a delta in 60 Hz ticks. */
#define CV_FN_FRAME_PACE func_0050CE68
#define CV_OG_FRAME_PACE cv_original_0050CE68
/* SRT: read-only guest state. Source of address facts: Kapdap (MIT). */
#define CV_SRT_TIME          0x00BB3E38u
#define CV_SRT_ROOM          0x00BB3E4Cu
#define CV_SRT_STATUS        0x00BDE709u
#define CV_SRT_HEALTH        0x00BDEA9Cu
#define CV_SRT_CHARACTER     0x00BB361Cu
#define CV_SRT_SCREEN        0x00BB35E5u   /* u8, 4 = the rank screen after the ending (LiveSplit reads the same) */
#define CV_SRT_INVENTORY     0x00BB3808u
#define CV_SRT_ENEMIES       0x00BDEBF8u
#define CV_SRT_ENEMY_COUNT   0x00BDE318u
#define CV_SRT_DIFFICULTY    0x00BB3624u
#define CV_SRT_SAVES         0x00BB3618u
#define CV_SRT_RETRY         0x00BB3E42u
#define CV_SRT_FAS           0x00BB3E40u
#define CV_SRT_RDX           0x00BDE16Cu
#define CV_SRT_DOOR_FLAG     0x00BB35FFu

#define CV_TOC             0x00A7AE70u
/* OPTION menu (native_pc_menu.cpp) */
#define CV_MENU_CURSOR     0x00BAE690u
#define CV_MENU_INPUT      0x00BB30F0u
#define CV_MENU_REPEAT     0x00BB30F4u
#define CV_MENU_DIALOG     0x00AC315Cu
#define CV_MENU_PULSE      0x00BAE6ACu
#define CV_MENU_ROW_TEXT   0x00BAEB98u   /* the menu draw's row buffer: EU 0xBBED98, JP 0xBAEB18 */
#define CV_SCREEN_SETTINGS_PTR 0x00AE812Cu
#define CV_FN_MENU_RESET   func_0002A038
#define CV_FN_MENU_INPUT   func_0002EF38
#define CV_FN_MENU_COLOR   func_001BB688
#define CV_FN_MENU_SOUND   func_00195928
#define CV_FN_MENU_FRAME   func_0002B0B0
#define CV_OG_MENU_RESET   cv_original_0002A038
#define CV_OG_MENU_INPUT   cv_original_0002EF38
#define CV_OG_MENU_COLOR   cv_original_001BB688
/* opening logos and intro movie (boot_skip.cpp) */
#define CV_TITLE_STATE     0x00BAE67Cu
#define CV_FN_TITLE        func_0002AEC4
#define CV_FN_LOGO         func_001FF7C0
#define CV_OG_TITLE        cv_original_0002AEC4
#define CV_OG_LOGO         cv_original_001FF7C0
/* Remove Door Animations (patches.json has the same site) */
#define CV_DOOR_SKIP_SITE  0x001AE304u
/* The guest libc memset and memmove, done natively (cv_native_libc.cpp). */
/* pointer to the headers of the per-frame pools, and where their reset calls memset */
#define CV_FRAME_POOLS 0x00A73C68u
#define CV_FRAME_POOL_RESET_LR 0x00012644u
#define CV_FN_MEMSET  func_007B5568
#define CV_OG_MEMSET  cv_original_007B5568
#define CV_FN_MEMMOVE func_007AD0E0
#define CV_OG_MEMMOVE cv_original_007AD0E0
/* Native 3D math / Ninja matrix library (cv_native_math.cpp). */
#define CV_MATH_SIN_TABLE       0x00ACC948u
#define CV_MATH_UNIT_M33_CONST  0x001CC850u
#define CV_MATH_CUR_MTX         0x00AAEB00u
#define CV_MATH_STACK_DEPTH     0x00ADC948u
#define CV_MATH_STACK_MAX       0x00ADC94Cu
#define CV_FN_MATH_SINCOS       func_001CC364
#define CV_OG_MATH_SINCOS       cv_original_001CC364
#define CV_FN_MATH_COPY_MTX     func_001CC858
#define CV_OG_MATH_COPY_MTX     cv_original_001CC858
#define CV_FN_MATH_GET_MTX      func_001CCACC
#define CV_OG_MATH_GET_MTX      cv_original_001CCACC
#define CV_FN_MATH_ROTATE_X     func_001CCF24
#define CV_OG_MATH_ROTATE_X     cv_original_001CCF24
#define CV_FN_MATH_ROTATE_Y     func_001CD000
#define CV_OG_MATH_ROTATE_Y     cv_original_001CD000
#define CV_FN_MATH_ROTATE_Z     func_001CD0E8
#define CV_OG_MATH_ROTATE_Z     cv_original_001CD0E8
#define CV_FN_MATH_CALC_POINT   func_001CD824
#define CV_OG_MATH_CALC_POINT   cv_original_001CD824
#define CV_FN_MATH_CALC_VEC     func_001CDA4C
#define CV_OG_MATH_CALC_VEC     cv_original_001CDA4C
#define CV_FN_MATH_TRANSLATE_V  func_001CDD20
#define CV_OG_MATH_TRANSLATE_V  cv_original_001CDD20
#define CV_FN_MATH_SCALE_V      func_001CDE40
#define CV_OG_MATH_SCALE_V      cv_original_001CDE40
#define CV_FN_MATH_PUSH_MTX     func_001CDEFC
#define CV_OG_MATH_PUSH_MTX     cv_original_001CDEFC
#define CV_FN_MATH_POP_MTX      func_001CDF6C
#define CV_OG_MATH_POP_MTX      cv_original_001CDF6C
#define CV_FN_MATH_UNIT_ROT     func_001CCA80
#define CV_OG_MATH_UNIT_ROT     cv_original_001CCA80
#define CV_FN_MATH_PUSH_EX      func_001CCB40
#define CV_OG_MATH_PUSH_EX      cv_original_001CCB40
#define CV_FN_MATH_UNIT_MTX     func_001CCC0C
#define CV_OG_MATH_UNIT_MTX     cv_original_001CCC0C
#define CV_FN_MATH_GET_CUR      func_001CCC68
#define CV_OG_MATH_GET_CUR      cv_original_001CCC68
#define CV_FN_MATH_TRANSLATE    func_001CCE18
#define CV_OG_MATH_TRANSLATE    cv_original_001CCE18
#define CV_FN_MATH_ROTATE_XYZ   func_001CD1C4
#define CV_OG_MATH_ROTATE_XYZ   cv_original_001CD1C4
#define CV_FN_MATH_ADD_VEC      func_001CD9E4
#define CV_OG_MATH_ADD_VEC      cv_original_001CD9E4
#define CV_FN_MATH_SUB_VEC      func_001CDA18
#define CV_OG_MATH_SUB_VEC      cv_original_001CDA18
#define CV_FN_MATH_ROTATE_EX    func_001CDDAC
#define CV_OG_MATH_ROTATE_EX    cv_original_001CDDAC
#define CV_FN_MATH_CALC_VEC2    func_001CDFA8
#define CV_OG_MATH_CALC_VEC2    cv_original_001CDFA8
#define CV_FN_MATH_SIN          func_001CC260
#define CV_OG_MATH_SIN          cv_original_001CC260
#define CV_FN_MATH_COS          func_001CC2E0
#define CV_OG_MATH_COS          cv_original_001CC2E0
#define CV_FN_MATH_SQRT         func_001CC464
#define CV_OG_MATH_SQRT         cv_original_001CC464
#define CV_FN_MATH_INV_SQRT     func_001CC470
#define CV_OG_MATH_INV_SQRT     cv_original_001CC470
#define CV_FN_MATH_LERP_VEC     func_001CC48C
#define CV_OG_MATH_LERP_VEC     cv_original_001CC48C
#define CV_FN_MATH_POP_EX       func_001CCBC4
#define CV_OG_MATH_POP_EX       cv_original_001CCBC4
#define CV_FN_MATH_TRANSPOSE    func_001CD5C4
#define CV_OG_MATH_TRANSPOSE    cv_original_001CD5C4
#define CV_FN_MATH_CALC_PT_CUR  func_001CD8B0
#define CV_OG_MATH_CALC_PT_CUR  cv_original_001CD8B0
#define CV_FN_MATH_UNIT_VEC     func_001CDAC0
#define CV_OG_MATH_UNIT_VEC     cv_original_001CDAC0
#define CV_FN_MATH_SCALOR       func_001CDB28
#define CV_OG_MATH_SCALOR       cv_original_001CDB28
#define CV_FN_MATH_SCALOR2      func_001CDB60
#define CV_OG_MATH_SCALOR2      cv_original_001CDB60
#define CV_FN_MATH_CROSS        func_001CDC78
#define CV_OG_MATH_CROSS        cv_original_001CDC78
#define CV_FN_MATH_DOT          func_001CDCF8
#define CV_OG_MATH_DOT          cv_original_001CDCF8
#define CV_FN_MATH_MEMCPY8      func_001CE028
#define CV_OG_MATH_MEMCPY8      cv_original_001CE028
#define CV_FN_MATH_MEMCPY32     func_001CE094
#define CV_OG_MATH_MEMCPY32     cv_original_001CE094
/* Batch 3: heavy-stage hot PPU functions (cv_native_heavy.cpp). */
#define CV_HEAVY_VTABLE_DERIVED 0x008EFAD0u
#define CV_HEAVY_VTABLE_BASE    0x008F4D88u
#define CV_HEAVY_BIND_CNT       0x00AEB250u
#define CV_HEAVY_BIND_TEX       0x00BA116Cu
#define CV_HEAVY_MORPH_TBL      0x00CAB910u
#define CV_HEAVY_MORPH_SCALE    0x001665D4u
#define CV_HEAVY_SHADER_MGR     0x00AEBB5Cu
#define CV_HEAVY_HASH_FLAG      0x00ADCC5Cu
#define CV_HEAVY_HASH_TBL       0x00ADCC60u
#define CV_FN_HEAVY_CMDBUF_GROW func_0027BA20
#define CV_FN_HEAVY_CTOR_DRV    func_00215CEC
#define CV_OG_HEAVY_CTOR_DRV    cv_original_00215CEC
#define CV_FN_HEAVY_CTOR_WRAP   func_00287024
#define CV_OG_HEAVY_CTOR_WRAP   cv_original_00287024
#define CV_FN_HEAVY_CTOR_BASE   func_00286FA0
#define CV_OG_HEAVY_CTOR_BASE   cv_original_00286FA0
#define CV_FN_HEAVY_SHADER_COPY func_004C50A8
#define CV_OG_HEAVY_SHADER_COPY cv_original_004C50A8
#define CV_FN_HEAVY_SHADER_BIND func_004C5FB0
#define CV_OG_HEAVY_SHADER_BIND cv_original_004C5FB0
#define CV_FN_HEAVY_MORPH_LERP  func_001665D8
#define CV_OG_HEAVY_MORPH_LERP  cv_original_001665D8
#define CV_FN_HEAVY_SHADER_PRM  func_004C55E4
#define CV_OG_HEAVY_SHADER_PRM  cv_original_004C55E4
#define CV_FN_HEAVY_HASH_FIND   func_001CF714
#define CV_OG_HEAVY_HASH_FIND   cv_original_001CF714
#define CV_FN_HEAVY_STATE_SET   func_0034ADE8
#define CV_OG_HEAVY_STATE_SET   cv_original_0034ADE8
/* Batch 4: frustum culling, render-state hash, and Ninja strip builder. */
#define CV_FN_HEAVY_FRUSTUM     func_002840F0
#define CV_OG_HEAVY_FRUSTUM     cv_original_002840F0
#define CV_FN_HEAVY_STATE_HASH  func_00548D6C
#define CV_OG_HEAVY_STATE_HASH  cv_original_00548D6C
#define CV_FN_HEAVY_STATE_APP   func_005488AC
#define CV_HEAVY_CRC_TBL        0x008EA334u
#define CV_FN_HEAVY_STRIP_BUILD func_001D21B8
#define CV_OG_HEAVY_STRIP_BUILD cv_original_001D21B8
#define CV_FN_HEAVY_ALLOC       func_000124F4
#define CV_FN_HEAVY_GETTEX      func_0001634C
#define CV_FN_HEAVY_CACHE_INS   func_001CF838
#define CV_HEAVY_STRIP_OVR_FLAG 0x00ADCBECu
#define CV_HEAVY_STRIP_VTABLE   0x008EE640u
#define CV_HEAVY_STRIP_TEX_MGR  0x00A73CD0u
#define CV_HEAVY_STRIP_SCALE_F  0x001D2198u
#define CV_HEAVY_STRIP_COL1     0x00AAECA8u
#define CV_HEAVY_STRIP_COL2     0x00ADE890u
#define CV_HEAVY_STRIP_LIST_MGR 0x00AAEB6Cu
/* Return to the title (cv_title_return.cpp): the Game Over task (called once a frame it fades out, cleans the room up and writes
 * system+0x64 = 0x300048), the sound bank stop and the sound manager pointer (as cv_save_library.cpp's load). JP body checked against the EU one. */
#define CV_FN_TITLE_RETURN_TASK func_001AF100
#define CV_FN_STOP_BANK func_00259C4C
#define CV_SOUND_MANAGER 0x00AB5F64u
#elif defined(CV_REGION_US)
#define CV_TITLE_ID        "NPUB30467"
/* Engine frame pacing: uses real time and emits a delta in 60 Hz ticks. */
#define CV_FN_FRAME_PACE func_0050C578
#define CV_OG_FRAME_PACE cv_original_0050C578
/* SRT: read-only guest state. Source of address facts: Kapdap (MIT). */
#define CV_SRT_TIME          0x00BB3DB8u
#define CV_SRT_ROOM          0x00BB3DCCu
#define CV_SRT_STATUS        0x00BDE689u
#define CV_SRT_HEALTH        0x00BDEA1Cu
#define CV_SRT_CHARACTER     0x00BB359Cu
#define CV_SRT_SCREEN        0x00BB3565u   /* u8, 4 = the rank screen after the ending (LiveSplit reads the same) */
#define CV_SRT_INVENTORY     0x00BB3788u
#define CV_SRT_ENEMIES       0x00BDEB78u
#define CV_SRT_ENEMY_COUNT   0x00BDE298u
#define CV_SRT_DIFFICULTY    0x00BB35A4u
#define CV_SRT_SAVES         0x00BB3598u
#define CV_SRT_RETRY         0x00BB3DC2u
#define CV_SRT_FAS           0x00BB3DC0u
#define CV_SRT_RDX           0x00BDE0ECu
#define CV_SRT_DOOR_FLAG     0x00BB357Fu

#define CV_TOC             0x00A7AE70u
#define CV_MENU_CURSOR     0x00BAE610u
#define CV_MENU_INPUT      0x00BB3070u
#define CV_MENU_REPEAT     0x00BB3074u
#define CV_MENU_DIALOG     0x00AC30DCu
#define CV_MENU_PULSE      0x00BAE62Cu
#define CV_MENU_ROW_TEXT   0x00BAEB18u
#define CV_SCREEN_SETTINGS_PTR 0x00AE80ACu
#define CV_FN_MENU_RESET   func_0002A038
#define CV_FN_MENU_INPUT   func_0002EF60
#define CV_FN_MENU_COLOR   func_001BB5E0
#define CV_FN_MENU_SOUND   func_00195968
#define CV_FN_MENU_FRAME   func_0002B0D8
#define CV_OG_MENU_RESET   cv_original_0002A038
#define CV_OG_MENU_INPUT   cv_original_0002EF60
#define CV_OG_MENU_COLOR   cv_original_001BB5E0
#define CV_TITLE_STATE     0x00BAE5FCu
#define CV_FN_TITLE        func_0002AEEC
#define CV_FN_LOGO         func_001FF46C
#define CV_OG_TITLE        cv_original_0002AEEC
#define CV_OG_LOGO         cv_original_001FF46C
#define CV_DOOR_SKIP_SITE  0x001AE25Cu
/* The guest libc memset and memmove, done natively (cv_native_libc.cpp). */
/* pointer to the headers of the per-frame pools, and where their reset calls memset */
#define CV_FRAME_POOLS 0x00A73C68u
#define CV_FRAME_POOL_RESET_LR 0x00012644u
#define CV_FN_MEMSET  func_007B4C78
#define CV_OG_MEMSET  cv_original_007B4C78
#define CV_FN_MEMMOVE func_007AC7F0
#define CV_OG_MEMMOVE cv_original_007AC7F0
/* Native 3D math / Ninja matrix library (cv_native_math.cpp). */
#define CV_MATH_SIN_TABLE       0x00ACC8C8u
#define CV_MATH_UNIT_M33_CONST  0x001CC6D0u
#define CV_MATH_CUR_MTX         0x00AAEA44u
#define CV_MATH_STACK_DEPTH     0x00ADC8C8u
#define CV_MATH_STACK_MAX       0x00ADC8CCu
#define CV_FN_MATH_SINCOS       func_001CC1E4
#define CV_OG_MATH_SINCOS       cv_original_001CC1E4
#define CV_FN_MATH_COPY_MTX     func_001CC6D8
#define CV_OG_MATH_COPY_MTX     cv_original_001CC6D8
#define CV_FN_MATH_GET_MTX      func_001CC94C
#define CV_OG_MATH_GET_MTX      cv_original_001CC94C
#define CV_FN_MATH_ROTATE_X     func_001CCDA4
#define CV_OG_MATH_ROTATE_X     cv_original_001CCDA4
#define CV_FN_MATH_ROTATE_Y     func_001CCE80
#define CV_OG_MATH_ROTATE_Y     cv_original_001CCE80
#define CV_FN_MATH_ROTATE_Z     func_001CCF68
#define CV_OG_MATH_ROTATE_Z     cv_original_001CCF68
#define CV_FN_MATH_CALC_POINT   func_001CD6A4
#define CV_OG_MATH_CALC_POINT   cv_original_001CD6A4
#define CV_FN_MATH_CALC_VEC     func_001CD8CC
#define CV_OG_MATH_CALC_VEC     cv_original_001CD8CC
#define CV_FN_MATH_TRANSLATE_V  func_001CDBA0
#define CV_OG_MATH_TRANSLATE_V  cv_original_001CDBA0
#define CV_FN_MATH_SCALE_V      func_001CDCC0
#define CV_OG_MATH_SCALE_V      cv_original_001CDCC0
#define CV_FN_MATH_PUSH_MTX     func_001CDD7C
#define CV_OG_MATH_PUSH_MTX     cv_original_001CDD7C
#define CV_FN_MATH_POP_MTX      func_001CDDEC
#define CV_OG_MATH_POP_MTX      cv_original_001CDDEC
#define CV_FN_MATH_UNIT_ROT     func_001CC900
#define CV_OG_MATH_UNIT_ROT     cv_original_001CC900
#define CV_FN_MATH_PUSH_EX      func_001CC9C0
#define CV_OG_MATH_PUSH_EX      cv_original_001CC9C0
#define CV_FN_MATH_UNIT_MTX     func_001CCA8C
#define CV_OG_MATH_UNIT_MTX     cv_original_001CCA8C
#define CV_FN_MATH_GET_CUR      func_001CCAE8
#define CV_OG_MATH_GET_CUR      cv_original_001CCAE8
#define CV_FN_MATH_TRANSLATE    func_001CCC98
#define CV_OG_MATH_TRANSLATE    cv_original_001CCC98
#define CV_FN_MATH_ROTATE_XYZ   func_001CD044
#define CV_OG_MATH_ROTATE_XYZ   cv_original_001CD044
#define CV_FN_MATH_ADD_VEC      func_001CD864
#define CV_OG_MATH_ADD_VEC      cv_original_001CD864
#define CV_FN_MATH_SUB_VEC      func_001CD898
#define CV_OG_MATH_SUB_VEC      cv_original_001CD898
#define CV_FN_MATH_ROTATE_EX    func_001CDC2C
#define CV_OG_MATH_ROTATE_EX    cv_original_001CDC2C
#define CV_FN_MATH_CALC_VEC2    func_001CDE28
#define CV_OG_MATH_CALC_VEC2    cv_original_001CDE28
#define CV_FN_MATH_SIN          func_001CC0E0
#define CV_OG_MATH_SIN          cv_original_001CC0E0
#define CV_FN_MATH_COS          func_001CC160
#define CV_OG_MATH_COS          cv_original_001CC160
#define CV_FN_MATH_SQRT         func_001CC2E4
#define CV_OG_MATH_SQRT         cv_original_001CC2E4
#define CV_FN_MATH_INV_SQRT     func_001CC2F0
#define CV_OG_MATH_INV_SQRT     cv_original_001CC2F0
#define CV_FN_MATH_LERP_VEC     func_001CC30C
#define CV_OG_MATH_LERP_VEC     cv_original_001CC30C
#define CV_FN_MATH_POP_EX       func_001CCA44
#define CV_OG_MATH_POP_EX       cv_original_001CCA44
#define CV_FN_MATH_TRANSPOSE    func_001CD444
#define CV_OG_MATH_TRANSPOSE    cv_original_001CD444
#define CV_FN_MATH_CALC_PT_CUR  func_001CD730
#define CV_OG_MATH_CALC_PT_CUR  cv_original_001CD730
#define CV_FN_MATH_UNIT_VEC     func_001CD940
#define CV_OG_MATH_UNIT_VEC     cv_original_001CD940
#define CV_FN_MATH_SCALOR       func_001CD9A8
#define CV_OG_MATH_SCALOR       cv_original_001CD9A8
#define CV_FN_MATH_SCALOR2      func_001CD9E0
#define CV_OG_MATH_SCALOR2      cv_original_001CD9E0
#define CV_FN_MATH_CROSS        func_001CDAF8
#define CV_OG_MATH_CROSS        cv_original_001CDAF8
#define CV_FN_MATH_DOT          func_001CDB78
#define CV_OG_MATH_DOT          cv_original_001CDB78
#define CV_FN_MATH_MEMCPY8      func_001CDEA8
#define CV_OG_MATH_MEMCPY8      cv_original_001CDEA8
#define CV_FN_MATH_MEMCPY32     func_001CDF14
#define CV_OG_MATH_MEMCPY32     cv_original_001CDF14
/* Batch 3: heavy-stage hot PPU functions (cv_native_heavy.cpp). */
#define CV_HEAVY_VTABLE_DERIVED 0x008EF220u
#define CV_HEAVY_VTABLE_BASE    0x008F44D8u
#define CV_HEAVY_BIND_CNT       0x00AEB1D0u
#define CV_HEAVY_BIND_TEX       0x00BA10ECu
#define CV_HEAVY_MORPH_TBL      0x00CAB890u
#define CV_HEAVY_MORPH_SCALE    0x00166624u
#define CV_HEAVY_SHADER_MGR     0x00AEBADCu
#define CV_HEAVY_HASH_FLAG      0x00ADCBDCu
#define CV_HEAVY_HASH_TBL       0x00ADCBE0u
#define CV_FN_HEAVY_CMDBUF_GROW func_0027B130
#define CV_FN_HEAVY_CTOR_DRV    func_002153FC
#define CV_OG_HEAVY_CTOR_DRV    cv_original_002153FC
#define CV_FN_HEAVY_CTOR_WRAP   func_00286734
#define CV_OG_HEAVY_CTOR_WRAP   cv_original_00286734
#define CV_FN_HEAVY_CTOR_BASE   func_002866B0
#define CV_OG_HEAVY_CTOR_BASE   cv_original_002866B0
#define CV_FN_HEAVY_SHADER_COPY func_004C47B8
#define CV_OG_HEAVY_SHADER_COPY cv_original_004C47B8
#define CV_FN_HEAVY_SHADER_BIND func_004C56C0
#define CV_OG_HEAVY_SHADER_BIND cv_original_004C56C0
#define CV_FN_HEAVY_MORPH_LERP  func_00166628
#define CV_OG_HEAVY_MORPH_LERP  cv_original_00166628
#define CV_FN_HEAVY_SHADER_PRM  func_004C4CF4
#define CV_OG_HEAVY_SHADER_PRM  cv_original_004C4CF4
#define CV_FN_HEAVY_HASH_FIND   func_001CF594
#define CV_OG_HEAVY_HASH_FIND   cv_original_001CF594
#define CV_FN_HEAVY_STATE_SET   func_0034A4F8
#define CV_OG_HEAVY_STATE_SET   cv_original_0034A4F8
/* Batch 4: frustum culling, render-state hash, and Ninja strip builder. */
#define CV_FN_HEAVY_FRUSTUM     func_00283800
#define CV_OG_HEAVY_FRUSTUM     cv_original_00283800
#define CV_FN_HEAVY_STATE_HASH  func_0054847C
#define CV_OG_HEAVY_STATE_HASH  cv_original_0054847C
#define CV_FN_HEAVY_STATE_APP   func_00547FBC
#define CV_HEAVY_CRC_TBL        0x008E9A84u
#define CV_FN_HEAVY_STRIP_BUILD func_001D2038
#define CV_OG_HEAVY_STRIP_BUILD cv_original_001D2038
#define CV_FN_HEAVY_ALLOC       func_000124F4
#define CV_FN_HEAVY_GETTEX      func_0001634C
#define CV_FN_HEAVY_CACHE_INS   func_001CF6B8
#define CV_HEAVY_STRIP_OVR_FLAG 0x00ADCB6Cu
#define CV_HEAVY_STRIP_VTABLE   0x008EDD90u
#define CV_HEAVY_STRIP_TEX_MGR  0x00A73CD0u
#define CV_HEAVY_STRIP_SCALE_F  0x001D2018u
#define CV_HEAVY_STRIP_COL1     0x00AAEBECu
#define CV_HEAVY_STRIP_COL2     0x00ADE810u
#define CV_HEAVY_STRIP_LIST_MGR 0x00AAEAB0u
/* Return to the title (cv_title_return.cpp): the Game Over task (called once a frame it fades out, cleans the room up and writes
 * system+0x64 = 0x300048), the sound bank stop and the sound manager pointer (as cv_save_library.cpp's load). US body checked against the EU one. */
#define CV_FN_TITLE_RETURN_TASK func_001AF058
#define CV_FN_STOP_BANK func_0025935C
#define CV_SOUND_MANAGER 0x00AB5EA8u
#else
#define CV_TITLE_ID        "NPEB00553"
/* Engine frame pacing: uses real time and emits a delta in 60 Hz ticks. */
#define CV_FN_FRAME_PACE func_0050E538
#define CV_OG_FRAME_PACE cv_original_0050E538
/* SRT: read-only guest state. Source of address facts: Kapdap (MIT). */
#define CV_SRT_TIME          0x00BC40B8u
#define CV_SRT_ROOM          0x00BC40CCu
#define CV_SRT_STATUS        0x00BEE989u
#define CV_SRT_HEALTH        0x00BEED1Cu
#define CV_SRT_CHARACTER     0x00BC389Cu
#define CV_SRT_SCREEN        0x00BC3865u   /* u8, 4 = the rank screen after the ending (LiveSplit reads the same) */
#define CV_SRT_INVENTORY     0x00BC3A88u
#define CV_SRT_ENEMIES       0x00BEEE78u
#define CV_SRT_ENEMY_COUNT   0x00BEE598u
#define CV_SRT_DIFFICULTY    0x00BC38A4u
#define CV_SRT_SAVES         0x00BC3898u
#define CV_SRT_RETRY         0x00BC40C2u
#define CV_SRT_FAS           0x00BC40C0u
#define CV_SRT_RDX           0x00BEE3ECu
#define CV_SRT_DOOR_FLAG     0x00BC387Fu

#define CV_TOC             0x00A8AE70u
#define CV_MENU_CURSOR     0x00BBE910u
#define CV_MENU_INPUT      0x00BC3370u
#define CV_MENU_REPEAT     0x00BC3374u
#define CV_MENU_DIALOG     0x00AD33DCu
#define CV_MENU_PULSE      0x00BBE92Cu
#define CV_MENU_ROW_TEXT   0x00BBEE18u
#define CV_SCREEN_SETTINGS_PTR 0x00AF83ACu
#define CV_FN_MENU_RESET   func_0002A468
#define CV_FN_MENU_INPUT   func_0002F3D0
#define CV_FN_MENU_COLOR   func_001BD060
#define CV_FN_MENU_SOUND   func_00197308
#define CV_FN_MENU_FRAME   func_0002B548
#define CV_OG_MENU_RESET   cv_original_0002A468
#define CV_OG_MENU_INPUT   cv_original_0002F3D0
#define CV_OG_MENU_COLOR   cv_original_001BD060
#define CV_TITLE_STATE     0x00BBE8FCu
#define CV_FN_TITLE        func_0002B35C
#define CV_FN_LOGO         func_0020140C
#define CV_OG_TITLE        cv_original_0002B35C
#define CV_OG_LOGO         cv_original_0020140C
#define CV_DOOR_SKIP_SITE  0x001AFCCCu
/* The guest libc memset and memmove, done natively (cv_native_libc.cpp). */
/* pointer to the headers of the per-frame pools, and where their reset calls memset */
#define CV_FRAME_POOLS 0x00A83C68u
#define CV_FRAME_POOL_RESET_LR 0x00012644u
#define CV_FN_MEMSET  func_007B6C38
#define CV_OG_MEMSET  cv_original_007B6C38
#define CV_FN_MEMMOVE func_007AE7B0
#define CV_OG_MEMMOVE cv_original_007AE7B0
/* Native 3D math / Ninja matrix library (cv_native_math.cpp). */
#define CV_MATH_SIN_TABLE       0x00ADCBC8u
#define CV_MATH_UNIT_M33_CONST  0x001CE4F0u
#define CV_MATH_CUR_MTX         0x00ABED90u
#define CV_MATH_STACK_DEPTH     0x00AECBC8u
#define CV_MATH_STACK_MAX       0x00AECBCCu
#define CV_FN_MATH_SINCOS       func_001CE004
#define CV_OG_MATH_SINCOS       cv_original_001CE004
#define CV_FN_MATH_COPY_MTX     func_001CE4F8
#define CV_OG_MATH_COPY_MTX     cv_original_001CE4F8
#define CV_FN_MATH_GET_MTX      func_001CE76C
#define CV_OG_MATH_GET_MTX      cv_original_001CE76C
#define CV_FN_MATH_ROTATE_X     func_001CEBC4
#define CV_OG_MATH_ROTATE_X     cv_original_001CEBC4
#define CV_FN_MATH_ROTATE_Y     func_001CECA0
#define CV_OG_MATH_ROTATE_Y     cv_original_001CECA0
#define CV_FN_MATH_ROTATE_Z     func_001CED88
#define CV_OG_MATH_ROTATE_Z     cv_original_001CED88
#define CV_FN_MATH_CALC_POINT   func_001CF4C4
#define CV_OG_MATH_CALC_POINT   cv_original_001CF4C4
#define CV_FN_MATH_CALC_VEC     func_001CF6EC
#define CV_OG_MATH_CALC_VEC     cv_original_001CF6EC
#define CV_FN_MATH_TRANSLATE_V  func_001CF9C0
#define CV_OG_MATH_TRANSLATE_V  cv_original_001CF9C0
#define CV_FN_MATH_SCALE_V      func_001CFAE0
#define CV_OG_MATH_SCALE_V      cv_original_001CFAE0
#define CV_FN_MATH_PUSH_MTX     func_001CFB9C
#define CV_OG_MATH_PUSH_MTX     cv_original_001CFB9C
#define CV_FN_MATH_POP_MTX      func_001CFC0C
#define CV_OG_MATH_POP_MTX      cv_original_001CFC0C
#define CV_FN_MATH_UNIT_ROT     func_001CE720
#define CV_OG_MATH_UNIT_ROT     cv_original_001CE720
#define CV_FN_MATH_PUSH_EX      func_001CE7E0
#define CV_OG_MATH_PUSH_EX      cv_original_001CE7E0
#define CV_FN_MATH_UNIT_MTX     func_001CE8AC
#define CV_OG_MATH_UNIT_MTX     cv_original_001CE8AC
#define CV_FN_MATH_GET_CUR      func_001CE908
#define CV_OG_MATH_GET_CUR      cv_original_001CE908
#define CV_FN_MATH_TRANSLATE    func_001CEAB8
#define CV_OG_MATH_TRANSLATE    cv_original_001CEAB8
#define CV_FN_MATH_ROTATE_XYZ   func_001CEE64
#define CV_OG_MATH_ROTATE_XYZ   cv_original_001CEE64
#define CV_FN_MATH_ADD_VEC      func_001CF684
#define CV_OG_MATH_ADD_VEC      cv_original_001CF684
#define CV_FN_MATH_SUB_VEC      func_001CF6B8
#define CV_OG_MATH_SUB_VEC      cv_original_001CF6B8
#define CV_FN_MATH_ROTATE_EX    func_001CFA4C
#define CV_OG_MATH_ROTATE_EX    cv_original_001CFA4C
#define CV_FN_MATH_CALC_VEC2    func_001CFC48
#define CV_OG_MATH_CALC_VEC2    cv_original_001CFC48
#define CV_FN_MATH_SIN          func_001CDF00
#define CV_OG_MATH_SIN          cv_original_001CDF00
#define CV_FN_MATH_COS          func_001CDF80
#define CV_OG_MATH_COS          cv_original_001CDF80
#define CV_FN_MATH_SQRT         func_001CE104
#define CV_OG_MATH_SQRT         cv_original_001CE104
#define CV_FN_MATH_INV_SQRT     func_001CE110
#define CV_OG_MATH_INV_SQRT     cv_original_001CE110
#define CV_FN_MATH_LERP_VEC     func_001CE12C
#define CV_OG_MATH_LERP_VEC     cv_original_001CE12C
#define CV_FN_MATH_POP_EX       func_001CE864
#define CV_OG_MATH_POP_EX       cv_original_001CE864
#define CV_FN_MATH_TRANSPOSE    func_001CF264
#define CV_OG_MATH_TRANSPOSE    cv_original_001CF264
#define CV_FN_MATH_CALC_PT_CUR  func_001CF550
#define CV_OG_MATH_CALC_PT_CUR  cv_original_001CF550
#define CV_FN_MATH_UNIT_VEC     func_001CF760
#define CV_OG_MATH_UNIT_VEC     cv_original_001CF760
#define CV_FN_MATH_SCALOR       func_001CF7C8
#define CV_OG_MATH_SCALOR       cv_original_001CF7C8
#define CV_FN_MATH_SCALOR2      func_001CF800
#define CV_OG_MATH_SCALOR2      cv_original_001CF800
#define CV_FN_MATH_CROSS        func_001CF918
#define CV_OG_MATH_CROSS        cv_original_001CF918
#define CV_FN_MATH_DOT          func_001CF998
#define CV_OG_MATH_DOT          cv_original_001CF998
#define CV_FN_MATH_MEMCPY8      func_001CFCC8
#define CV_OG_MATH_MEMCPY8      cv_original_001CFCC8
#define CV_FN_MATH_MEMCPY32     func_001CFD34
#define CV_OG_MATH_MEMCPY32     cv_original_001CFD34
/* Batch 3: heavy-stage hot PPU functions (cv_native_heavy.cpp). */
#define CV_HEAVY_VTABLE_DERIVED 0x008F1BD0u
#define CV_HEAVY_VTABLE_BASE    0x008F6E88u
#define CV_HEAVY_BIND_CNT       0x00AFB4D0u
#define CV_HEAVY_BIND_TEX       0x00BB13ECu
#define CV_HEAVY_MORPH_TBL      0x00CBBB90u
#define CV_HEAVY_MORPH_SCALE    0x00167F1Cu
#define CV_HEAVY_SHADER_MGR     0x00AFBDDCu
#define CV_HEAVY_HASH_FLAG      0x00AECEDCu
#define CV_HEAVY_HASH_TBL       0x00AECEE0u
#define CV_FN_HEAVY_CMDBUF_GROW func_0027D0F0
#define CV_FN_HEAVY_CTOR_DRV    func_002173CC
#define CV_OG_HEAVY_CTOR_DRV    cv_original_002173CC
#define CV_FN_HEAVY_CTOR_WRAP   func_002886F4
#define CV_OG_HEAVY_CTOR_WRAP   cv_original_002886F4
#define CV_FN_HEAVY_CTOR_BASE   func_00288670
#define CV_OG_HEAVY_CTOR_BASE   cv_original_00288670
#define CV_FN_HEAVY_SHADER_COPY func_004C6778
#define CV_OG_HEAVY_SHADER_COPY cv_original_004C6778
#define CV_FN_HEAVY_SHADER_BIND func_004C7680
#define CV_OG_HEAVY_SHADER_BIND cv_original_004C7680
#define CV_FN_HEAVY_MORPH_LERP  func_00167F20
#define CV_OG_HEAVY_MORPH_LERP  cv_original_00167F20
#define CV_FN_HEAVY_SHADER_PRM  func_004C6CB4
#define CV_OG_HEAVY_SHADER_PRM  cv_original_004C6CB4
#define CV_FN_HEAVY_HASH_FIND   func_001D13B4
#define CV_OG_HEAVY_HASH_FIND   cv_original_001D13B4
#define CV_FN_HEAVY_STATE_SET   func_0034C4B8
#define CV_OG_HEAVY_STATE_SET   cv_original_0034C4B8
/* Batch 4: frustum culling, render-state hash, and Ninja strip builder. */
#define CV_FN_HEAVY_FRUSTUM     func_002857C0
#define CV_OG_HEAVY_FRUSTUM     cv_original_002857C0
#define CV_FN_HEAVY_STATE_HASH  func_0054A43C
#define CV_OG_HEAVY_STATE_HASH  cv_original_0054A43C
#define CV_FN_HEAVY_STATE_APP   func_00549F7C
#define CV_HEAVY_CRC_TBL        0x008EC434u
#define CV_FN_HEAVY_STRIP_BUILD func_001D3E58
#define CV_OG_HEAVY_STRIP_BUILD cv_original_001D3E58
#define CV_FN_HEAVY_ALLOC       func_000124F4
#define CV_FN_HEAVY_GETTEX      func_0001634C
#define CV_FN_HEAVY_CACHE_INS   func_001D14D8
#define CV_HEAVY_STRIP_OVR_FLAG 0x00AECE6Cu
#define CV_HEAVY_STRIP_VTABLE   0x008F0740u
#define CV_HEAVY_STRIP_TEX_MGR  0x00A83CD0u
#define CV_HEAVY_STRIP_SCALE_F  0x001D3E38u
#define CV_HEAVY_STRIP_COL1     0x00ABEF38u
#define CV_HEAVY_STRIP_COL2     0x00AEEB10u
#define CV_HEAVY_STRIP_LIST_MGR 0x00ABEDFCu
/* Return to the title (cv_title_return.cpp): the Game Over task (called once a frame it fades out, cleans the room up and writes
 * system+0x64 = 0x300048), the sound bank stop and the sound manager pointer (as cv_save_library.cpp's load). */
#define CV_FN_TITLE_RETURN_TASK func_001B0AC8
#define CV_FN_STOP_BANK func_0025B32C
#define CV_SOUND_MANAGER 0x00AC61F4u
#endif
