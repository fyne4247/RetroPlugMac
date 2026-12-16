// Keep access to SameBoy internals on the C side. The Game Boy struct's
// bitfields have different layouts under Clang's C and C++ compilers.
#include "MgbNoteEdges.h"
#include <gb.h>
#include <string.h>

// A short per-voice crossfade. A release continues from the last sample,
// including when a new note starts before the previous fade is finished.
static void ramp(MgbVoice* voice, bool playing, unsigned rate, double left, double right)
{
	if (playing != voice->playing) {
		voice->playing = playing;
		voice->progress = 0;
		voice->from_left = voice->left;
		voice->from_right = voice->right;
	}

	if (voice->progress < 1) {
		// 4 ms attack and 1 ms release at any host sample rate.
		voice->progress += (playing ? 250.0 : 1000.0) / rate;
		const double t = voice->progress < 1 ? voice->progress : 1;
		const double mix = t * t * (3 - 2 * t);
		left = voice->from_left + mix * (left - voice->from_left);
		right = voice->from_right + mix * (right - voice->from_right);
	}
	voice->left = left;
	voice->right = right;
}

// SameBoy mixes a 4-bit sample v as (15 - 2*v) * master volume. Remove
// each voice's expected DC level before the high-pass filter can turn a
// DAC switch into a thump, even at the lowest note velocity.
static void filter_channel(GB_gameboy_t* gb, GB_channel_t channel, GB_sample_t* sample)
{
	MgbNoteEdges* edges = gb->apu_output.channel_filter_context;
	MgbVoice* voice = &edges->voices[channel];
	const GB_apu_t* apu = &gb->apu;
	const uint8_t* io = gb->io_registers;
	const bool agb = gb->model > GB_MODEL_CGB_E;
	bool playing = apu->is_active[channel] && !gb->apu_output.channel_muted[channel];
	// The output accumulator is intentionally absent from save states.
	// A zero nibble normally produces a positive DAC voltage. On restore,
	// wait for the first real voltage before subtracting that bias.
	const GB_sample_t current = gb->apu_output.current_sample[channel];
	if (!apu->samples[channel] && !current.left && !current.right) playing = false;
	double bias = 0;

	if (channel == GB_WAVE) {
		const unsigned shift = apu->wave_channel.shift;
		playing = playing && shift < 4;
		if (playing) {
			unsigned sum = 0;
			for (unsigned i = 0; i < 16; ++i) {
				const unsigned byte = io[GB_IO_WAV_START + i];
				sum += ((byte >> 4) >> shift) + ((byte & 15) >> shift);
			}
			bias = 15.0 - sum / 16.0;
			if (agb) bias = -bias;
		}
	} else {
		// The pulse duty is the fraction of high samples per cycle.
		static const double duty[] = {0.125, 0.25, 0.5, 0.75};
		const bool noise = channel == GB_NOISE;
		const unsigned volume = noise ? apu->noise_channel.current_volume
			: apu->square_channels[channel].current_volume;
		const double fraction = noise ? 0.5 : duty[io[channel == GB_SQUARE_1 ? GB_IO_NR11 : GB_IO_NR21] >> 6];
		playing = playing && volume > 0;
		bias = 15.0 - 2.0 * fraction * volume + (agb ? volume : 0);
	}

	const unsigned pan = io[GB_IO_NR51];
	const unsigned volume = io[GB_IO_NR50];
	double left = 0, right = 0;
	if (playing) {
		if (pan & (0x10 << channel))
			left = sample->left - bias * CH_STEP * (((volume >> 4) & 7) + 1);
		if (pan & (1 << channel))
			right = sample->right - bias * CH_STEP * ((volume & 7) + 1);
	}
	ramp(voice, playing, gb->apu_output.sample_rate, left, right);
	sample->left = (int16_t)voice->left;
	sample->right = (int16_t)voice->right;
}

void mgb_set_note_edges(GB_gameboy_t* gb, MgbNoteEdges* edges)
{
	if (edges && gb->apu_output.channel_filter_context != edges)
		memset(edges, 0, sizeof(*edges));
	gb->apu_output.channel_filter_context = edges;
	gb->apu_output.channel_filter = edges ? filter_channel : NULL;
}
