-- Host blocks span zero, one, or several of LSDj's 24 ticks per quarter note.
local base = "src/retroplug/scripts/"
package.path = base .. "audio/?.lua;" .. base .. "common/?.lua;" .. package.path
local Clock = require("PpqGenerator")

local function check(rate, tempo, blocks)
	local pos, count, size = 0, 0, 0
	local interval = rate * 60 / (tempo * 24)
	local clock = Clock(24, function(tick, offset)
		assert(offset >= 0 and offset < size, "clock outside render block")
		assert(tick == count % 24, "missing or repeated tick at " .. count)
		assert(pos + offset == math.floor(count * interval + 1e-6), "wrong sample for tick " .. count)
		count = count + 1
	end)
	clock:setTempo(tempo)
	clock:setSampleRate(rate)
	local i = 1
	while pos < rate * 6 do
		size = blocks[i]
		clock:update(pos * tempo / (60 * rate), size)
		pos = pos + size
		i = i % #blocks + 1
	end
	assert(count == math.ceil(pos / interval - 1e-8), "lost clock pulses")
end

check(48000, 120, {2048})
check(44100, 137, {64, 128, 257, 1024, 4096})
check(96000, 260, {1, 64, 999, 1000, 1001, 8192})
check(48000, 120, {1000})
local ticks = {}
local clock = Clock(24, function(tick, offset) table.insert(ticks, {tick, offset}) end)
clock:setSampleRate(48000)
clock:update(0.25 / 24, 750)
assert(#ticks == 0, "invented a pulse before the next boundary")
clock:update(1 / 24, 1000)
assert(#ticks == 1 and ticks[1][1] == 1 and ticks[1][2] == 0)
clock:reset()
ticks = {}
clock:setCycleRange(0.5, 1)
clock:update(23.5 / 24, 2200)
assert(#ticks == 2 and ticks[1][1] == 12 and ticks[1][2] == 500)
assert(ticks[2][1] == 13 and ticks[2][2] == 1500)
clock:reset()
clock:setCycleRange(0, 1 / 24)
clock:update(0, 1000)
clock:update(0, 1000)
assert(#ticks == 4 and ticks[3][1] == 0 and ticks[4][1] == 0)
clock:setCycleRange(nil, nil)
clock:setTempo(60)
ticks = {}
clock:update(-1 / 24, 2400)
assert(#ticks == 2 and ticks[1][1] == 23 and ticks[2][1] == 0 and ticks[2][2] == 2000)
print("PASS: every MIDI clock pulse in variable buffers, count-in and loop wrap")
