local dialog = require("dialog")
local log = require("log")

local function handleError(err, action, name)
	if err ~= nil then
		local details = type(err) == "table" and err.msg or tostring(err)
		local message = "Could not " .. action .. " " .. name .. ".\n" .. details
		log.error(message)
		dialog.showError(message)
	end
end

local function loadHandler(filter, name, cb)
	return function()
		dialog.loadFile(filter, function(path)
			handleError(cb(path), "load", name)
		end)
	end
end

local function saveHandler(filter, name, forceDialog, cb)
	return function()
		if forceDialog == true then
			dialog.saveFile(filter, function(path)
				handleError(cb(path), "save", name)
			end)
		else
			handleError(cb(), "save", name)
		end
	end
end

return {
	loadHandler = loadHandler,
	saveHandler = saveHandler,
	handleError = handleError
}
