local fs = require("fs")
local Error = require("Error")
local pathutil = require("pathutil")

local function loadPathOrData(data)
	if type(data) == "string" then
		-- Is a path, load the data
		local fileData = fs.load(data)
		if fileData ~= nil then return fileData end
		return nil, Error("Failed to load " .. data)
	elseif type(data) == "userdata" then
		-- TODO: Check if this is a DataBuffer
		return data
	end

	return nil, Error("Unable to load data of type '" .. type(data) .. "'")
end

local function isRom(data)
	-- Require a complete cartridge header before looking up the title.
	return data ~= nil and not isNullPtr(data) and data:size() >= 0x150
end

local function readRom(data)
	if type(data) == "string" and (pathutil.ext(data) or ""):lower() == "zip" then
		local zip = ZipReader.new(data)
		local function read()
			if not zip:isValid() then return nil end
			for _, entry in ipairs(zip:entries()) do
				local ext = (pathutil.ext(entry.name) or ""):lower()
				if ext == "gb" or ext == "gbc" then
					local rom = zip:read(entry.name)
					if isRom(rom) then return rom end
				end
			end
		end
		local ok, rom = pcall(read)
		zip:close()
		if ok and rom then return rom end
		return nil, Error("No readable Game Boy cartridge found in " .. data)
	end
	local fileData, err = loadPathOrData(data)
	if err then return nil, err end
	if not isRom(fileData) then return nil, Error("Missing or incomplete Game Boy cartridge header") end
	return fileData
end

return {
	loadPathOrData = loadPathOrData,
	isRom = isRom,
	readRom = readRom
}
