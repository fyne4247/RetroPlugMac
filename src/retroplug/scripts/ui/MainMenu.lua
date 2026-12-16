local dialog = require("dialog")
local menuutil = require("util.menu")
local inpututil = require("util.input")
local pathutil = require("pathutil")
local filters = require("filters")
local fileutil = require("util.file")
local Globals = require("Globals")

local NO_ACTIVE_SYSTEM = 0
local MAX_SYSTEMS = 4

local MainMenu = {}

function MainMenu.loadProjectOrRom()
	return menuutil.loadHandler({ filters.PROJECT_FILTER, filters.ROM_FILTER, filters.ZIPPED_ROM_FILTER }, "project", function(path)
		local ext = (pathutil.ext(path) or ""):lower()
		if ext == "rplg" or ext == "retroplug" then
			return Project.load(path)
		elseif ext == "gb" or ext == "gbc" or ext == "zip" then
			return Project.loadRom(path, NO_ACTIVE_SYSTEM, nil, true)
		end
	end)
end

local function loadRom(idx, model)
	return menuutil.loadHandler({ filters.ROM_FILTER, filters.ZIPPED_ROM_FILTER }, "ROM", function(path)
		return Project.loadRom(path, idx, model)
	end)
end

local function loadSram(system, reset)
	return menuutil.loadHandler({ filters.SAV_FILTER }, "SAV", function(path)
		return system:loadSram(path, reset)
	end)
end

local function loadState(system, reset)
	return menuutil.loadHandler({ filters.STATE_FILTER }, "state", function(path)
		return system:loadState(path, reset)
	end)
end

local function saveProject(forceDialog)
	forceDialog = forceDialog or Project.path == ""
	return menuutil.saveHandler({ filters.PROJECT_FILTER }, "project", forceDialog, function(path)
		return Project.save(path, true)
	end)
end

local function saveSram(system, forceDialog)
	return menuutil.saveHandler({ filters.SAV_FILTER }, "SAV", forceDialog, function(path)
		return system:saveSram(path)
	end)
end

local function saveState(system, forceDialog)
	return menuutil.saveHandler({ filters.STATE_FILTER }, "state", forceDialog, function(path)
		return system:saveState(path)
	end)
end

local function projectMenu(menu)
	local settings = Project.settings
	local selected = Project.getSelected()
	local canDuplicate = true

	if selected ~= nil and selected.desc.state == SystemState.RomMissing then
		canDuplicate = false
	end

	menu:action("New", function() Project.clear() end)
		:action("Load...", MainMenu.loadProjectOrRom())
		:action("Save", saveProject(false))
		:action("Save As...", saveProject(true))
		:separator()
		:subMenu("Save Options")
			:multiSelect({ "Prefer SRAM", "Prefer State" }, settings.saveType, function(v)
				settings.saveType = v
				for _, system in ipairs(Project.systems) do
					system.state.resumeMgbSnapshot = nil
				end
			end)
			:separator()
			:select("Include ROM", settings.includeRom, function(v) settings.includeRom = v end)
			:parent()
		:separator()
		:subMenu("Add System", #Project.systems < MAX_SYSTEMS)
			:action("Load ROM...", loadRom(NO_ACTIVE_SYSTEM, GameboyModel.Auto))
			:action("Duplicate Selected", function()
				Project.duplicateSystem(Project.getSelectedIndex())
			end, canDuplicate)
			:parent()
		:action("Remove System", function() Project.removeSystem(Project.getSelectedIndex()) end, #Project.systems > 1)
		:subMenu("Layout")
			:multiSelect({ "Auto", "Row", "Column", "Grid" }, settings.layout, function(v) settings.layout = v end)
			:parent()
		:subMenu("Zoom")
			:multiSelect({ "1x", "2x", "3x", "4x" }, settings.zoom - 1, function(v) settings.zoom = v + 1 end)
			:parent()
		:separator()
		-- This build declares only stereo output. Keep older routing
		-- values in project files without offering an ineffective switch.
		:subMenu("Audio Routing")
			:title("Stereo Mixdown (all systems)")
			:parent()
		:subMenu("MIDI Routing")
			:multiSelect({
				"All Channels to All Systems",
				"Four Channels Per System",
				"One Channel Per System",
			}, settings.midiRouting, function(v)
				settings.midiRouting = v
				Project.updateSettings()
			end)
end

local function systemMenu(menu, system)
	menu:action("Load ROM...", loadRom(system.desc.idx + 1, GameboyModel.Auto))
		:subMenu("Load ROM As")
			:action("AGB...", loadRom(system.desc.idx + 1, GameboyModel.Agb))
			:action("CGB C (default)...", loadRom(system.desc.idx + 1, GameboyModel.CgbC))
			:action("CGB E...", loadRom(system.desc.idx + 1, GameboyModel.CgbE))
			:action("DMG B...", loadRom(system.desc.idx + 1, GameboyModel.DmgB))
			:parent()
		:action("Reset", function() system:reset() end)
		:subMenu("Reset As")
			:action("AGB", function() system:reset(GameboyModel.Agb) end)
			:action("CGB C (default)", function() system:reset(GameboyModel.CgbC) end)
			:action("CGB E", function() system:reset(GameboyModel.CgbE) end)
			:action("DMG B", function() system:reset(GameboyModel.DmgB) end)
			:parent()
		:separator()
		:action("New .sav", function() system:clearSram(true) end)
		:action("Load .sav...", loadSram(system, true))
		:action("Save .sav", saveSram(system, false))
		:action("Save .sav As...", saveSram(system, true))
		:separator()
		:action("Load State...", loadState(system, true))
		:action("Save State", saveState(system, false))
		:action("Save State As...", saveState(system, true))
		--[[:separator()
		:subMenu("UI Components")
			:parent()
		:subMenu("Audio Components")]]
end

function MainMenu.findMissingRom(romPath)
	dialog.loadFile({ filters.ROM_FILTER, filters.ZIPPED_ROM_FILTER }, function(path)
		if path then
			local romData, err = fileutil.readRom(path)
			if err then return menuutil.handleError(err, "locate", "ROM") end
			for _, system in ipairs(Project.systems) do
				if system.desc.state == SystemState.RomMissing and romPath == system.desc.romPath then
					system:installRom(romData, path, true)
				end
			end
		end
	end)
end

local function getKeyIndex(table, key)
	local i = 0
	for k, v in pairs(table) do
		if k == key then return i end
		i = i + 1
	end
end

local function getKeyAt(table, idx)
	local i = 0
	for k, v in pairs(table) do
		if i == idx then return k end
		i = i + 1
	end
end

local function getInputConfigName(config)
	if config ~= nil then
		if config.name ~= nil then
			return config.name
		end

		return config.filename
	end

	return nil
end

local function generateInputMenu(selected, menu, inputType)
	local inputNames = {}
	local maps = {}

	local current = selected.inputMap[inputType].filename
	local currentIdx = -1

	for _, v in ipairs(Globals.inputConfigs) do
		local map = v[inputType]
		if map ~= nil then
			if map.filename == current then currentIdx = #maps end
			table.insert(maps, map)
			table.insert(inputNames, getInputConfigName(v.config))
		end
	end

	menu:multiSelect(inputNames, currentIdx, function(v)
		if selected.desc.romName:match("^MGB") then selected:buttons():releaseAllDuration(0) end
		local target = selected.inputMap
		target[inputType] = maps[v + 1]
		selected:setInputMap(target)
	end)
end

local function generateMainMenu(menu)
	local selected = Project.getSelected()

	-- Logic can suspend audio while stopped. The cartridge and its settings
	-- remain available during a video timeout.
	local loaded = selected.desc.state == SystemState.Running or selected.desc.state == SystemState.VideoFeedLost
	if selected.desc.state == SystemState.Initialized or loaded then
		menu:title(selected.desc.romName)
		if selected.desc.romName:match("^MGB") then
			menu:title("Drag a value up or down to edit")
			local editKey = inpututil.buttonKey(selected, Button.A)
			if editKey then menu:title("Hold " .. editKey .. " and tap a direction to edit") end
		end
		menu:separator()
	end

	projectMenu(menu:subMenu("Project"))

	if loaded then
		systemMenu(menu:subMenu("System"), selected)

		local sameBoySettings = selected.desc.sameBoySettings
		local settingsMenu = menu:subMenu("Settings")

		generateInputMenu(selected, settingsMenu:subMenu("Keyboard"), "key")
		generateInputMenu(selected, settingsMenu:subMenu("Pad"), "pad")

		if selected.desc.romName:match("^MGB") then
			settingsMenu:separator()
				:select("Soften mGB note edges", sameBoySettings.softenMgbNotes, function(v)
					sameBoySettings.softenMgbNotes = v
					selected:updateSettings()
				end)
		end

		settingsMenu:separator()
			:action("Open Settings Folder...", function()
				nativeshell.openShellFolder(nativeshell.getConfigPath())
			end)
			:parent()
			:separator()
			:select("Game Link", sameBoySettings.gameLink, function(v)
				sameBoySettings.gameLink = v
				selected:updateSettings()
			end)
	elseif selected.desc.state == SystemState.RomMissing then
		menu:action("Find Missing ROM...", function() MainMenu.findMissingRom(selected.desc.romPath) end)
	end
end

local function generateStartMenu(menu)
	menu:action("Load Project or ROM...", MainMenu.loadProjectOrRom())
		:subMenu("Load ROM As...")
			:action("AGB...", loadRom(NO_ACTIVE_SYSTEM, GameboyModel.Agb))
			:action("CGB C (default)...", loadRom(NO_ACTIVE_SYSTEM, GameboyModel.CgbC))
			:action("CGB E...", loadRom(NO_ACTIVE_SYSTEM, GameboyModel.CgbE))
			:action("DMG B...", loadRom(NO_ACTIVE_SYSTEM, GameboyModel.DmgB))
end

function MainMenu.generateMenu(menu)
	if Project.getSelectedIndex() ~= 0 then
		generateMainMenu(menu)
	else
		generateStartMenu(menu)
	end
end

return MainMenu
