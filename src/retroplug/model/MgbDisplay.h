#pragma once

#include <cstddef>
#include <cstdint>

// The stock and Wave64 cartridges draw the same two cursor arrows. Read
// their sprite positions with the frame, without touching cartridge RAM.
struct MgbDisplay {
	int column = -1;
	int row = -1;
	bool off = false;
	bool busy = false;

	static MgbDisplay read(const uint8_t* sprites, size_t size, bool lcdOn, bool busy) {
		// Game Boy sprites contain Y, X, tile and flags. The top arrow is
		// sprite 26. The next four sprites mark the selected rows.
		if (!sprites || size < 31 * 4) return {};
		const auto* top = sprites + 26 * 4;
		const int x = top[1] - 31;
		if (top[0] != 49 || top[2] != 0x80 || x < 0 || x % 32 || x / 32 >= 4) return {};
		if (!lcdOn) return {-1, -1, true, busy};
		const int column = x / 32;
		for (int i = 0; i < 4; ++i) {
			const auto* arrow = top + 4 * (i + 1);
			// Leave multi-column edits to the keyboard.
			if (i != column && arrow[1]) return {};
		}
		const auto* side = top + 4 * (column + 1);
		const int y = side[0] - 57;
		if (side[1] != 24 + x || side[2] != 0x79 || y < 0 || y % 8 || y / 8 >= 9) return {};
		return {column, y / 8, false, busy};
	}
};
