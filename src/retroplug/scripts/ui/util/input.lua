local util = require("util")

local module = {}

-- Respect cartridge-specific bindings on the live input path, too. For
-- example the LSDj Shift shortcut would otherwise hold Select on mGB.
local function matchesRom(map, name)
	local filter = map.config.romName
	if filter == nil then return true end
	if not name or type(filter) ~= "string" then return false end
	-- The Game Boy title field may be padded with zero bytes.
	name = name:match("^[^%z]*")
	if filter:sub(-1) == "*" then
		return name:sub(1, #filter - 1) == filter:sub(1, -2)
	end
	return name == filter
end

-- Look up the actual mapping, including user-authored profiles.
function module.buttonKey(system, button)
	for _, map in ipairs(system.inputMap.key.system) do
		if matchesRom(map, system.desc.romName) then
			for code, target in pairs(map.lookup) do
				if target == button then
					for name, key in pairs(Key) do
						if key == code then return name end
					end
				end
			end
		end
	end
end

function module.mgbKeyHint(system, key)
	if not system or not system.desc.romName:match("^MGB") then return "" end
	for _, map in ipairs(system.inputMap.key.system) do
		if matchesRom(map, system.desc.romName) then
			local button = map.lookup[key]
			if button == Button.Select then return "Select" end
			if button == Button.Start then return "All notes off" end
			if button == Button.A then return "Tap a direction" end
			if button ~= nil then return "" end
		end
	end
	-- A and S are unassigned in the older Default profile.
	if key == Key.A or key == Key.S then
		local edit = module.buttonKey(system, Button.A)
		if edit then return "Hold " .. edit .. " to edit" end
	end
	return ""
end

local function matchCombo(combos, pressed)
	for combo, v in pairs(combos) do
		if #combo == #pressed then
			local match = true
			for i = 1, #combo, 1 do
				if combo[i] ~= pressed[i] then
					match = false
					break
				end
			end

			if match == true then
				return v
			end
		end
	end
end

function module.handleInput(mapGroup, key, down, pressed, hooks, system)
	local handled = false
	local active = system or System
	for _, map in ipairs(mapGroup) do
		if not matchesRom(map, active and active.desc.romName) then goto continue end
		-- Do a basic map from key to button
		local found = map.lookup[key]
		if found ~= nil then
			if type(found) == "table" then
				if found.func ~= nil then
					if found.func(down, system) ~= false then
						handled = true
					end
				end
			elseif system ~= nil then
				for _, fn in ipairs(hooks) do
					if fn(found, down) ~= false then
						handled = true
					end
				end

				local buttons = system:buttons()
				if handled == false and buttons ~= nil then
					if down == true then
						buttons:holdDuration(found, 0)
					else
						buttons:releaseDuration(found, 0)
					end

					handled = true
				end
			end
		end

		-- If the key is being pressed look for combos
		if down == true then
			local found = matchCombo(map.combos, pressed)
			if found ~= nil and type(found) == "table" then
				if found.func ~= nil then
					if found.func(down, system) ~= false then
						handled = true
					end
				end
			end
		end
		::continue::
	end

	return handled
end

function module.inputMap(config, map)
	if map == nil then
		map = config
		config = {}
	end

	local lookup = {}
	local combos = {}

	for k, v in pairs(map) do
		if type(k) == "number" then
			lookup[k] = v
		elseif type(k) == "table" then
			combos[k] = v
		end
	end

	return { config = config, lookup = lookup, combos = combos }
end

local function concatTarget(target, map, actions)
	for k, v in pairs(map) do
		if type(v) == "number" then
			target[k] = v
		elseif type(v) == "table" then
			local c = actions[string.lower(v.component)]
			if c ~= nil then
				local f = c[string.lower(v.action)]
				if f ~= nil then
					target[k] = f
				else
					print("Failed to find Action." .. v.component .. "." .. v.action)
				end
			else
				print("Failed to find Action." .. v.component .. "." .. v.action)
			end
		end
	end
end

function module.mergeInputMaps(source, target, actions, romName)
	for _, map in ipairs(source) do
		if matchesRom(map, romName) then
			concatTarget(target.lookup, map.lookup, actions)
			concatTarget(target.combos, map.combos, actions)
		end
	end
end

local function findInputConfig(configs, filename)
	for _, v in ipairs(configs) do
		if v.config.filename == filename then
			return v
		end
	end

	return nil
end

function module.getInputMap(inputConfigs, input)
	local keyMap = findInputConfig(inputConfigs, input.key)
	local padMap = findInputConfig(inputConfigs, input.pad)

	if keyMap == nil then
		keyMap = findInputConfig(inputConfigs, "default.lua")
		assert(keyMap)
	end

	if padMap == nil then
		padMap = findInputConfig(inputConfigs, "default.lua")
		assert(padMap)
	end

	return {
		key = keyMap.key,
		pad = padMap.pad
	}
end

return module
