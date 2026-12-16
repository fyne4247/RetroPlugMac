#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include "model/MgbDisplay.h"
#include "model/Project.h"

// Drive the cartridge with its normal buttons. The cursor must visibly
// arrive at the clicked value before a drag can change it.
class MgbMouse {
	std::weak_ptr<SystemDesc> _system;
	int _column = -1, _row = -1;
	float _startX = 0, _lastY = 0;
	int _steps = 0;
	int _panDirection = -1;
	bool _dragging = false;
	double _waitingMs = 0;

	static void tap(GameboyButtonStream& buttons, int key) {
		buttons.holdDuration(key, 0).releaseDuration(key, 0);
	}

	static void move(GameboyButtonStream& buttons, int distance, int size, int minus, int plus) {
		if (distance > size / 2) distance -= size;
		if (distance < -size / 2) distance += size;
		for (; distance < 0; ++distance) tap(buttons, minus);
		for (; distance > 0; --distance) tap(buttons, plus);
	}

public:
	void cancel() { *this = {}; }

	void begin(const SystemDescPtr& system, const MgbDisplay& screen, float x, float y) {
		cancel();
		auto& buttons = system->buttons;
		const auto& area = system->area;
		if (system->romName.compare(0, 3, "MGB") || !area.contains({x, y}) ||
			screen.busy || buttons.getCount() || buttons.anyHeld()) return;
		if (screen.off) {
			buttons.holdDuration(ButtonType::Select, 0);
			tap(buttons, ButtonType::A);
			buttons.releaseDuration(ButtonType::Select, 0);
			return;
		}
		if (screen.column < 0) return;
		const int px = static_cast<int>((x - area.x) * 160 / area.w);
		const int py = static_cast<int>((y - area.y) * 144 / area.h);
		// Only the two-digit value cells, excluding blank entries.
		if (px < 24 || px >= 136 || (px - 24) % 32 >= 16 || py < 40 || py >= 112) return;
		_column = (px - 24) / 32;
		_row = (py - 40) / 8;
		if (_row == 7 || (_column == 1 && _row == 3) ||
			(_column == 3 && (_row == 1 || _row == 3 || _row == 4))) return;
		move(buttons, _column - screen.column, 4, ButtonType::Left, ButtonType::Right);
		move(buttons, _row - screen.row, 9, ButtonType::Up, ButtonType::Down);
		_system = system;
		_dragging = true;
		_startX = x;
		_lastY = y;
	}

	void drag(float x, float y) {
		if (!_dragging) return;
		constexpr float pixelsPerStep = 8;
		// Pan is a choice of four directions, not a numeric increment.
		if (_row == 6) {
			const float dx = x - _startX, dy = y - _lastY;
			if (std::max(std::abs(dx), std::abs(dy)) < pixelsPerStep) return;
			const int direction = std::abs(dx) > std::abs(dy)
				? (dx < 0 ? ButtonType::Left : ButtonType::Right)
				: (dy < 0 ? ButtonType::Up : ButtonType::Down);
			if (direction != _panDirection) {
				_panDirection = direction;
				_steps = 1;
				_waitingMs = 0;
			}
			return;
		}
		const int delta = static_cast<int>((_lastY - y) / pixelsPerStep);
		_steps = std::clamp(_steps + delta, -8, 8);
		if (delta) _waitingMs = 0;
		_lastY -= delta * pixelsPerStep;
	}

	void end() { _dragging = false; }

	void update(const SystemDescPtr& system, const MgbDisplay& screen, double deltaMs) {
		if (!_steps || _system.lock() != system) return;
		// Never replay a stale drag when the host resumes rendering.
		_waitingMs += deltaMs;
		if (_waitingMs > 350) return cancel();
		if (screen.busy) return;
		auto& buttons = system->buttons;
		if (buttons.anyHeld() || screen.off) return cancel();
		if (buttons.getCount() || screen.column != _column || screen.row != _row) return;
		buttons.holdDuration(ButtonType::A, 0);
		while (_steps) {
			const int direction = _steps > 0 ? ButtonType::Right : ButtonType::Left;
			tap(buttons, _panDirection >= 0 ? _panDirection : direction);
			_steps += _steps > 0 ? -1 : 1;
		}
		buttons.releaseDuration(ButtonType::A, 0);
		if (!_dragging) cancel();
	}
};
