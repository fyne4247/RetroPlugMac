-- Run with Lua 5.3+ from the repository root.
local base = "src/retroplug/scripts/"
package.path = base .. "audio/?.lua;" .. base .. "common/?.lua;" .. package.path
require("component")
local midi = require("midi")
local event = require("util.component").emitComponentEvent
local components = { require("components.MidiPassthrough"), (require("components.LsdjArduinoboy")) }

local function system(name)
	local s = {
		desc = {romName = name}, sent = {},
		state = {arduinoboy = {syncMode = 1, lastRow = -1}}
	}
	function s:sendSerialByte(offset, byte)
		table.insert(self.sent, { offset, byte })
	end
	return s
end

local mgb, lsdj, other = system("MGB WAVE64"), system("LSDj_v9"), system("OTHER")
Project = {systems = {lsdj, mgb, other}}
System = lsdj
local function broadcast(msg)
	for _, target in ipairs(Project.systems) do
		event(components, "onMidi", target, msg)
	end
end

broadcast(midi.Message(183, 0xB2, 1, 127))
assert(#mgb.sent == 3, "unselected mGB missed a CC")
for i, byte in ipairs({0xB2, 1, 127}) do
	assert(mgb.sent[i][1] == 183 and mgb.sent[i][2] == byte)
end
assert(#lsdj.sent == 0 and #other.sent == 0)
System = mgb
broadcast(midi.Message(12, 0x92, 63, 95))
assert(#mgb.sent == 6 and #lsdj.sent == 0 and #other.sent == 0, "note leaked to another cart")
broadcast(midi.Message(23, 0xF8, 0, 0))
assert(#mgb.sent == 6, "clock padding would retrigger the last mGB status")
assert(#lsdj.sent == 1 and lsdj.sent[1][2] == 0xF8)
System = nil
event(components, "onPpq", 1, 154)
assert(#mgb.sent == 6 and #lsdj.sent == 2 and #other.sent == 0)
assert(lsdj.sent[2][1] == 154 and lsdj.sent[2][2] == 0xF8)
broadcast(midi.Message(0, 0xC2, 5, 0))
assert(#mgb.sent == 9 and mgb.sent[9][2] == 0, "mGB needs two data bytes for program change")
print("PASS: MIDI follows each cartridge, including clock, CC and program changes")
