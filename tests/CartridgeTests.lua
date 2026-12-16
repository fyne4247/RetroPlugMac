-- Run from the repository root with Lua 5.3+. No plug-in installation needed.
local base = "src/retroplug/scripts/"
package.path = base .. "ui/?.lua;" .. base .. "common/?.lua;" .. package.path
SystemType = {SameBoy = 1}
SystemState = {Initialized = 1, RomMissing = 2}
function isNullPtr(p) return p == nil end

local function rom(name, length)
	return {
		size = function() return length or 65536 end,
		slice = function(_, start, len)
			assert(start == 0x134 and len == 15)
			return {toString = function() return name end}
		end
	}
end

local oldState, sharedRam = {}, {contents = "preserve"}
local desc = {
	idx = 0, sameBoySettings = {model = 1}, romPath = "old.gb",
	stateData = oldState, sramData = sharedRam, sramPath = "old.sav",
	clearCartridgeState = function(self)
		self.stateData, self.sramData, self.sramPath = nil, nil, ""
	end
}
local files = {["short.gb"] = rom("", 50), ["new.gbc"] = rom("MGB NEW"), ["new.sav"] = {}}
local fs = require("fs")
fs.load = function(path) return files[path] end
fs.exists = function(path) return files[path] ~= nil end

local closed, loaded, cleared = 0, 0, 0
ZipReader = {new = function(path)
	return {
		isValid = function() return path ~= "invalid.zip" end,
		entries = function() return {{name = "README"}, {name = "test.GBC"}} end,
		read = function(_, entry)
			if path == "broken.zip" then error("cannot read") end
			if path == "working.ZIP" and entry == "test.GBC" then return rom("MGB ZIP") end
		end,
		close = function() closed = closed + 1 end
	}
end}

local Globals = require("Globals")
Globals.audioContext = {
	loadRom = function(_, d) assert(d == desc); loaded = loaded + 1 end,
	clearProject = function() cleared = cleared + 1 end
}
local SystemClass = require("System")
local Project = require("Project")
local system = SystemClass.fromSystemDesc(desc)
Project.systems[1] = system

for _, path in ipairs({"absent.gb", "short.gb", "invalid.zip", "empty.zip", "broken.zip"}) do
	assert(Project.loadRom(path, 0, 3, true))
	assert(Project.loadRom(path, 1, 3))
	assert(#Project.systems == 1 and loaded == 0 and cleared == 0)
	assert(desc.stateData == oldState and desc.sramData == sharedRam)
	assert(desc.sramPath == "old.sav" and desc.romPath == "old.gb" and desc.sameBoySettings.model == 1)
end
assert(closed == 6, "zip reader leak")

system:installRom(rom("MGB OLD"), "located.gb", true)
assert(loaded == 1 and desc.romPath == "located.gb")
assert(desc.stateData == oldState and desc.sramData == sharedRam)
assert(not Project.loadRom("new.gbc", 1, 3))
assert(loaded == 2 and desc.romName == "MGB NEW" and desc.sameBoySettings.model == 3)
assert(desc.stateData == nil and desc.sramData == files["new.sav"] and desc.sramPath == "new.sav")
assert(not Project.loadRom("working.ZIP", 1))
assert(loaded == 3 and desc.romName == "MGB ZIP" and closed == 7)
assert(desc.sramData == nil and desc.sramPath == "")
assert(sharedRam.contents == "preserve")
assert(system:loadSram("absent.sav", true))
assert(system:loadState("absent.state", true))
print("PASS: failed reads preserve the session, relinking resumes it, replacement starts clean")
