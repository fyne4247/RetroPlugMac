#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

struct GB_gameboy_s;

typedef struct {
	bool playing;
	double progress;
	double left, right;
	double from_left, from_right;
} MgbVoice;

typedef struct {
	MgbVoice voices[4];
} MgbNoteEdges;

// Pass NULL for the exact, unfiltered SameBoy signal.
void mgb_set_note_edges(struct GB_gameboy_s* gb, MgbNoteEdges* edges);

#ifdef __cplusplus
}
#endif
