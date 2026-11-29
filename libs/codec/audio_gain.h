#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Optional application controls. Default 100 leaves decoder output unchanged.
 * Channels: 0 streamed (music), 1 effects, 2 voices (character voices and movie audio). */
void ps3_audio_gain_set(int streamed,int effects);
void ps3_audio_gain_set_voice(int voice);
int ps3_audio_gain_percent(int channel);
void ps3_audio_gain_s16be(uint8_t* pcm,unsigned samples,int percent);
static inline float ps3_audio_gain_float(float sample,int percent) {return percent==100?sample:sample*(percent/100.f);}
/* Voice classification. The file layer reports every read of a file under
 * "sound/" into guest memory; ATRAC data whose buffer lies inside a range that
 * was last filled from "sound/voice" is a voice, anything else is music.
 * CV_AUDIO_LOG=1 writes a diagnostic line per classified read. */
void ps3_audio_track_read(const char* path,uint32_t guest_addr,uint64_t bytes);
/* Counts the sound system (re)initialisations: the game reads sound/bio_cv_cvdsman_disc*.srd at boot, at the
 * Disc 1 <-> Disc 2 swap and on the way back to the title. ms_atrac3.c silences the MultiStream voices left from
 * before (issue #56). */
unsigned ps3_audio_sound_reinit_count(void);
int ps3_audio_is_voice(uint32_t guest_addr);
int ps3_audio_log_enabled(void);
void ps3_audio_logf(const char* fmt, ...);
/* Content fingerprint: the voices are loose .at3 files (sound/voice/disc1|disc2) whose RIFF
 * headers are nearly unique. The index is built once from PS3_VFS_ROOT; ATRAC data whose
 * first PS3_AUDIO_FP_BYTES bytes match a voice file is a voice, wherever it was copied to. */
#define PS3_AUDIO_FP_BYTES 0x80
uint64_t ps3_audio_fingerprint(const uint8_t* riff,uint32_t bytes);   /* 0 when too short or not RIFF */
void ps3_audio_voice_index_add(uint64_t fingerprint);
void ps3_audio_voice_index_build(void);   /* once; scans <PS3_VFS_ROOT>/USRDIR/BHCV/nativePS3/sound/voice */
unsigned ps3_audio_voice_index_count(void);
/* 1 when riff[0..bytes) matches an indexed voice; *fingerprint always receives the value. */
int ps3_audio_is_voice_content(const uint8_t* riff,uint32_t bytes,uint64_t* fingerprint);
#ifdef __cplusplus
}
#endif
