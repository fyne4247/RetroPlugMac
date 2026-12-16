local MidiPassthrough = component({ name = "MIDI Passthrough", romName = "MGB" })

function MidiPassthrough.onMidi(system, message)
	-- The selected screen can be a different cartridge than the MIDI target.
	if not system.desc.romName:match("^MGB") then return end

	-- mGB ignores system status, but would treat its zero padding as new
	-- data for the previous note or CC. It expects two data bytes for
	-- channel messages, even program changes.
	if message.statusByte >= 0xF0 then return end
	system:sendSerialByte(message.offset, message.statusByte)
	system:sendSerialByte(message.offset, message.data1)
	system:sendSerialByte(message.offset, message.data2)
end

return MidiPassthrough
