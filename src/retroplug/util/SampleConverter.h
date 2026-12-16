#pragma once

#include <cstddef>
#include <cstdint>

namespace SampleConverter {
	inline void s16_to_f32(float* target, const int16_t* source, size_t count) {
		for (size_t i = 0; i < count; ++i) {
			// Signed PCM zero must be digital silence, even when systems are summed.
			target[i] = source[i] * (1.0f / 32768.0f);
		}
	}
}
