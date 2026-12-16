local class = require("class")

local PpqGenerator = class()
function PpqGenerator:init(resolution, cb)
	self._resolution = resolution
	self._cb = cb
	self._sampleRate = 44100
	self._tempo = 120
	self:updatePrecomputed()
end

function PpqGenerator:setSampleRate(rate)
	if rate > 0 and rate < math.huge and rate ~= self._sampleRate then
		self._sampleRate = rate
		self:updatePrecomputed()
	end
end

function PpqGenerator:setTempo(tempo)
	if tempo > 0 and tempo < math.huge and tempo ~= self._tempo then
		self._tempo = tempo
		self:updatePrecomputed()
	end
end

function PpqGenerator:setCycleRange(cycleStart, cycleEnd)
	self._cycleStart = cycleStart
	self._cycleEnd = cycleEnd
end

function PpqGenerator:updatePrecomputed()
	self._samplesPerTick = self._sampleRate * 60 / (self._tempo * self._resolution)
end

function PpqGenerator:reset()
	self._lastPosition = nil
end

-- Use half-open intervals so a tick exactly on the next buffer boundary
-- belongs to the next callback. Allow a millionth of a sample for rounding
-- when converting a host beat position back into an integer sample count.
local epsilon = 1e-6
local function emit(self, position, base, limit)
	local spacing = self._samplesPerTick
	local tick = math.ceil(position - epsilon / spacing)
	local offset = base + (tick - position) * spacing
	while offset < limit - epsilon do
		self._cb(tick % self._resolution, math.floor(offset + epsilon))
		tick = tick + 1
		offset = offset + spacing
	end
end

function PpqGenerator:update(songPos, sampleCount)
	local spacing = self._samplesPerTick
	if sampleCount <= 0 or spacing < 1 or math.abs(songPos) >= math.huge then return end
	-- A stopped host can leave its transport flag set for a final buffer.
	if not self._cycleStart and self._lastPosition == songPos then return end
	self._lastPosition = songPos
	local resolution = self._resolution
	local position = songPos * resolution
	local base = 0
	local first, last = self._cycleStart, self._cycleEnd
	if first and last and songPos < last and (last - first) * resolution * spacing >= 1 then
		local nextWrap = (last - songPos) * resolution * spacing
		while nextWrap < sampleCount - epsilon do
			emit(self, position, base, nextWrap)
			base = nextWrap
			position = first * resolution
			nextWrap = nextWrap + (last - first) * resolution * spacing
		end
	end
	emit(self, position, base, sampleCount)
end

return PpqGenerator
