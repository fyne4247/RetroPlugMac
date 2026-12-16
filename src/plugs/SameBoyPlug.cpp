#include "SameBoyPlug.h"

#include <algorithm>
#include <fstream>
#include <xxhash.h>

#include "retroplug/Constants.h"
#include "retroplug/util/SampleConverter.h"
#include "generated/bootroms/agb_boot.h"
#include "generated/bootroms/agb_boot_fast.h"
#include "generated/bootroms/cgb_boot.h"
#include "generated/bootroms/cgb_boot_fast.h"
#include "generated/bootroms/dmg_boot.h"
#include "generated/bootroms/dmg_boot_fast.h"
#include "generated/bootroms/sgb_boot.h"
#include "generated/bootroms/sgb2_boot.h"

extern "C" {
#include <gb.h>
}

const int LINK_TICKS_MAX = 3907;

const GB_model_t DEFAULT_GAMEBOY_MODEL = GB_model_t::GB_MODEL_CGB_C;


GB_model_t getGameboyModelId(GameboyModel model) {
	switch (model) {
		case GameboyModel::DmgB: return GB_model_t::GB_MODEL_DMG_B;
		case GameboyModel::CgbC: return GB_model_t::GB_MODEL_CGB_C;
		case GameboyModel::CgbE: return GB_model_t::GB_MODEL_CGB_E;
		case GameboyModel::Agb: return GB_model_t::GB_MODEL_AGB;
		default: return DEFAULT_GAMEBOY_MODEL;
	}
}

std::string_view findBootRom(GameboyModel model, bool fastBoot) {
	switch (model) {
		case GameboyModel::DmgB:
			if (fastBoot) return std::string_view((const char*)dmg_boot_fast, dmg_boot_fast_len);
			return std::string_view((const char*)dmg_boot, dmg_boot_len);
		case GameboyModel::Agb:
			if (fastBoot) return std::string_view((const char*)agb_boot_fast, agb_boot_fast_len);
			return std::string_view((const char*)agb_boot, agb_boot_len);
		//case GameboyModel::SgbNtsc: return std::string_view((const char*)sgb_boot, sgb_boot_len);
		//case GameboyModel::SgbPal: return std::string_view((const char*)sgb_boot, sgb_boot_len);
		//case GameboyModel::Sgb2: return std::string_view((const char*)sgb2_boot, sgb2_boot_len);
		case GameboyModel::CgbE:
		case GameboyModel::CgbC:
		default:
			if (fastBoot) {
				return std::string_view((const char*)cgb_boot_fast, cgb_boot_fast_len);
			} else {
				return std::string_view((const char*)cgb_boot, cgb_boot_len);
			}
	}

	return std::string_view((const char*)cgb_boot, cgb_boot_len);
}

SameBoyPlug::SameBoyPlug() {
	_dimensions.w = PIXEL_WIDTH;
	_dimensions.h = PIXEL_HEIGHT;

	//_audioScratchSize = 256;
	//_audioScratch = new int16_t[_audioScratchSize];
}

void SameBoyPlug::pressButtons(const StreamButtonPress* presses, size_t pressCount) {
	if (!pressCount) return;
	const double samplesPerMs = _sampleRate / 1000.0;
	// A press and release can arrive in a single block. Let mGB poll each
	// transition, including the gap between two taps of the same direction.
	// Stock mGB on the original DMG needs a full video frame per change.
	// Other cartridges retain the timing supplied by their input scripts.
	const double minimumMs = !_state.isMgb ? 0.0 : (_state.model == GameboyModel::DmgB ? 18.0 : 8.0);
	if (!_state.isMgb && _state.buttonQueue.empty()) _state.nextButtonFrame = _state.buttonFrame;
	_state.nextButtonFrame = std::max(_state.nextButtonFrame, _state.buttonFrame);
	for (size_t i = 0; i < pressCount; ++i) {
		const auto& press = presses[i];
		_state.buttonQueue.push({_state.nextButtonFrame, press.button, press.down});
		const double ms = std::max(minimumMs, press.duration);
		_state.nextButtonFrame += static_cast<uint64_t>(samplesPerMs * ms);
	}
}

static void applyButtons(SameBoyPlugState& state) {
	while (!state.buttonQueue.empty() && state.buttonQueue.front().frame <= state.buttonFrame + state.currentAudioFrames) {
		const auto& event = state.buttonQueue.front();
		GB_set_key_state(state.gb, (GB_key_t)event.button, event.down);
		state.buttonQueue.pop();
	}
}

static uint32_t rgbEncode(GB_gameboy_t* gb, uint8_t r, uint8_t g, uint8_t b) {
	return 255 << 24 | b << 16 | g << 8 | r;
}

static void vblankHandler(GB_gameboy_t* gb, GB_vblank_type_t type) {
	SameBoyPlugState* state = (SameBoyPlugState*)GB_get_user_data(gb);
	state->vblankOccurred = true;
}

static void audioHandler(GB_gameboy_t* gb, GB_sample_t* sample) {
	SameBoyPlugState* s = (SameBoyPlugState*)GB_get_user_data(gb);
	if (s->currentAudioFrames < s->audioBuffer.size()) {
		s->audioBuffer[s->currentAudioFrames].left = sample->left;
		s->audioBuffer[s->currentAudioFrames].right = sample->right;
	}
	s->currentAudioFrames++;
}

static void serialStart(GB_gameboy_t* gb, bool bit_received) {
	SameBoyPlugState* s = (SameBoyPlugState*)GB_get_user_data(gb);
	s->bitToSend = bit_received;
}

static bool serialEnd(GB_gameboy_t* gb) {
	SameBoyPlugState* s = (SameBoyPlugState*)GB_get_user_data(gb);

	bool ret = s->linkTargets.size() > 0 ? GB_serial_get_data_bit(s->linkTargets[0]->gb) : true;

	for (SameBoyPlugState* linkTarget : s->linkTargets) {
		GB_serial_set_data_bit(linkTarget->gb, s->bitToSend);
	}

	return ret;
}

static void loadBootRomHandler(GB_gameboy_t* gb, GB_boot_rom_t type) {
	SameBoyPlugState* s = (SameBoyPlugState*)GB_get_user_data(gb);
	std::string_view bootRom = findBootRom(s->model, s->fastBoot);
	GB_load_boot_rom_from_buffer(gb, (const unsigned char*)bootRom.data(), bootRom.size());
}

void SameBoyPlug::init(GameboyModel model) {
	assert(_state.gb == nullptr);

	_state.gb = GB_alloc();
	if (!_state.gb) throw std::bad_alloc();

	GB_init(_state.gb, getGameboyModelId(model));
	// An embedded synth must never poll the host process for debugger input.
	GB_set_async_input_callback(_state.gb, nullptr);

	GB_set_pixels_output(_state.gb, (uint32_t*)_state.frameBuffer);
	GB_set_sample_rate(_state.gb, 44100);
	GB_set_user_data(_state.gb, &_state);

	GB_set_boot_rom_load_callback(_state.gb, loadBootRomHandler);
	GB_set_rgb_encode_callback(_state.gb, rgbEncode);
	GB_set_vblank_callback(_state.gb, vblankHandler);
	GB_apu_set_sample_callback(_state.gb, audioHandler);
	GB_set_serial_transfer_bit_start_callback(_state.gb, serialStart);
	GB_set_serial_transfer_bit_end_callback(_state.gb, serialEnd);

	GB_set_color_correction_mode(_state.gb, GB_COLOR_CORRECTION_MODERN_BALANCED);
	GB_set_highpass_filter_mode(_state.gb, GB_HIGHPASS_ACCURATE);

	GB_set_rendering_disabled(_state.gb, true);
}

static void clearSerial(SameBoyPlugState& state) {
	state.serialQueue.clear();
	state.linkTicksRemain = 0;
	state.serialFrame = 0;
	state.bitToSend = true;
}

// Scheduled edits belong to the previous copy of the running cartridge.
static void clearMgbButtons(SameBoyPlugState& state) {
	if (!state.isMgb) return;
	while (!state.buttonQueue.empty()) state.buttonQueue.pop();
	state.nextButtonFrame = state.buttonFrame;
	GB_set_key_mask(state.gb, static_cast<GB_key_mask_t>(0));
}

void SameBoyPlug::setSettings(const SameBoySettings& settings) {
	if (_settings.gameLink != settings.gameLink) clearSerial(_state);
	_settings = settings;
	if (_state.gb) {
		// Mechanical switch bounce can turn a single key press into multiple
		// edits on mGB.
		if (_state.isMgb) GB_set_emulate_joypad_bouncing(_state.gb, false);
		mgb_set_note_edges(_state.gb, _state.isMgb && settings.softenMgbNotes ? &_state.noteEdges : nullptr);
	}
}

void SameBoyPlug::loadRom(const char* data, size_t size, const SameBoySettings& settings, bool fastBoot) {
	_settings = settings;

	_state.model = settings.model;
	_state.fastBoot = fastBoot;

	init(settings.model);

	GB_load_rom_from_buffer(_state.gb, (const uint8_t*)data, size);
	_state.isMgb = size >= 0x137 && memcmp(data + 0x134, "MGB", 3) == 0;
	setSettings(settings);
	GB_set_rendering_disabled(_state.gb, false);

	_resetSamples = (size_t)(_sampleRate / 2);
}

void SameBoyPlug::finishMgbBoot() {
	if (!_state.isMgb || !_state.fastBoot) return;

	// mGB enables serial during its splash screen, well before the main
	// loop can process notes. Both stock and Wave64 start polling the pad
	// continuously in that loop. Ignore isolated writes by the boot ROM.
	auto* gb = _state.gb;
	GB_set_joyp_write_callback(gb, [](GB_gameboy_t* machine, uint8_t) {
		++static_cast<SameBoyPlugState*>(GB_get_user_data(machine))->bootPadWrites;
	});
	GB_set_rendering_disabled(gb, true);
	unsigned readyFrames = 0;
	// Allow six emulated seconds for a cold DMG. Never run this loop from
	// the audio callback or when resuming a saved machine.
	for (unsigned frame = 0; frame < 360; ++frame) {
		_state.bootPadWrites = 0;
		GB_run_frame(gb);
		const bool serialReady = (GB_safe_read_memory(gb, 0xff02) & 0x81) == 0x80
			&& (GB_safe_read_memory(gb, 0xffff) & 8);
		if (serialReady && _state.bootPadWrites >= 2) {
			if (++readyFrames == 2) break;
		} else {
			readyFrames = 0;
		}
	}
	GB_set_joyp_write_callback(gb, nullptr);
	GB_set_rendering_disabled(gb, false);
	_state.currentAudioFrames = 0;
	_state.vblankOccurred = false;
	_resetSamples = 0;
}

void SameBoyPlug::reset(GameboyModel model, bool fastBoot) {
	_settings.model = model;

	_state.model = model;
	_state.fastBoot = fastBoot;

	GB_switch_model_and_reset(_state.gb, getGameboyModelId(model));
	clearSerial(_state);
	clearMgbButtons(_state);
	_state.noteEdges = {};
	setSettings(_settings);

	_resetSamples = (size_t)(_sampleRate / 2);
}

void SameBoyPlug::setSampleRate(double sampleRate) {
	GB_set_sample_rate(_state.gb, (uint32_t)sampleRate);
	_sampleRate = sampleRate;
}

size_t SameBoyPlug::saveStateSize() {
	return (size_t)GB_get_save_state_size(_state.gb);
}

size_t SameBoyPlug::sramSize() {
	// Stock mGB declares MBC1+RAM (0x02). Its 32 KiB of preset RAM is
	// accessible even though SameBoy reports no battery-backed data.
	const auto size = GB_save_battery_size(_state.gb);
	return _state.isMgb && size == 0 ? getSramData().size() : static_cast<size_t>(size);
}

bool SameBoyPlug::saveSram(char* data, size_t size) {
	if (!data || !size) return false;
	if (_state.isMgb && GB_save_battery_size(_state.gb) == 0) {
		auto ram = getSramData();
		if (!ram.data() || !ram.size() || size < ram.size()) return false;
		memcpy(data, ram.data(), ram.size());
		return true;
	}
	return GB_save_battery_to_buffer(_state.gb, (uint8_t*)data, size) == 0;
}

DataBuffer<char> SameBoyPlug::getSramData() {
	size_t size;
	uint16_t bank;
	void* data = GB_get_direct_access(_state.gb, GB_DIRECT_ACCESS_CART_RAM, &size, &bank);
	return DataBuffer<char>((char*)data, size, false);
}

uint64_t SameBoyPlug::hashSram(size_t start, size_t size) {
	size_t dataSize;
	uint16_t bank;
	char* data = (char*)GB_get_direct_access(_state.gb, GB_DIRECT_ACCESS_CART_RAM, &dataSize, &bank);

	if (start >= dataSize) {
		return 0;
	}
	
	if (size == 0 || size > dataSize - start) {
		size = dataSize - start;
	}

	return XXH3_64bits(data + start, size);
}

bool SameBoyPlug::loadSram(const char* data, size_t size, bool reset) {
	if (!data || !size) return false;
	// Reset erases battery-free RAM. Copy mGB presets only after that
	// reset and ignore padding left by old oversized .sav exports.
	if (_state.isMgb && GB_save_battery_size(_state.gb) == 0) {
		if (reset) this->reset(_settings.model, true);
		auto ram = getSramData();
		if (!ram.data() || !ram.size()) return false;
		memcpy(ram.data(), data, std::min(size, ram.size()));
		return true;
	}
	GB_load_battery_from_buffer(_state.gb, (const uint8_t*)data, size);
	if (reset) this->reset(_settings.model, true);

	return true;
}

bool SameBoyPlug::clearBattery(bool reset) {
	size_t size = sramSize();
	std::vector<char> d(size);
	memset(d.data(), 0, size);

	loadSram(d.data(), size, reset);

	return true;
}

size_t SameBoyPlug::saveState(char* target, size_t size) {
	size_t stateSize = GB_get_save_state_size(_state.gb);
	if (size >= stateSize) {
		GB_save_state_to_buffer(_state.gb, (uint8_t*)target);
		return stateSize;
	}

	return 0;
}

bool SameBoyPlug::loadState(const char* source, size_t size) {
	if (!_state.gb || !source || GB_get_save_state_size(_state.gb) != size) {
		return false;
	}

	if (GB_load_state_from_buffer(_state.gb, (const uint8_t*)source, size) != 0) {
		return false;
	}

	// A restored system is already running. The cold-boot mute would otherwise
	// swallow the first half second of a song when Logic reopens its AU.
	_resetSamples = 0;
	clearSerial(_state);
	clearMgbButtons(_state);
	_state.noteEdges = {};
	setSettings(_settings);
	return true;
}

void SameBoyPlug::setSetting(const std::string& name, int value) {
	if (name == "Color Correction") {
		GB_set_color_correction_mode(_state.gb, (GB_color_correction_mode_t)value);
	} else if (name == "High-pass Filter") {
		GB_set_highpass_filter_mode(_state.gb, (GB_highpass_mode_t)value);
	}
}

void SameBoyPlug::setLinkTargets(std::vector<SameBoyPlugPtr> linkTargets) {
	_state.linkTargets.clear();

	for (size_t i = 0; i < linkTargets.size(); i++) {
		_state.linkTargets.push_back(linkTargets[i]->getState());
	}
}

void SameBoyPlug::sendSerialByte(int offset, int byte) {
	// Linked Game Boys use the port themselves. Never accumulate a backlog
	// of external messages to play when the link is disconnected.
	if (_settings.gameLink) return;
	OffsetByte event{
		_state.serialFrame + static_cast<uint64_t>(offset > 0 ? offset : 0),
		static_cast<uint8_t>(byte)
	};
	auto& bytes = _state.serialQueue;
	if (bytes.empty() || bytes.back().frame <= event.frame) {
		bytes.push_back(event);
	} else {
		// The host's clock ticks are generated after incoming MIDI for the
		// block. Insert earlier ticks without splitting same-time messages.
		auto it = std::upper_bound(bytes.begin(), bytes.end(), event.frame,
			[](uint64_t frame, const OffsetByte& queued) { return frame < queued.frame; });
		bytes.insert(it, event);
	}
}

// This is called from the audio thread
void SameBoyPlug::update(size_t audioFrames) {
	_state.vblankOccurred = false;
	_state.audioBuffer.resize(audioFrames + AUDIO_CALLBACK_HEADROOM);

	while (_state.currentAudioFrames < audioFrames) {
		// MIDI offsets are relative to the beginning of the host block. A byte
		// can spill into the next block, but must never be sent early.
		if (_state.linkTicksRemain <= 0 && !_state.serialQueue.empty() &&
			_state.serialQueue.front().frame <= _state.serialFrame + _state.currentAudioFrames) {
			const auto byte = _state.serialQueue.front().byte;
			_state.serialQueue.pop_front();
			for (int i = 7; i >= 0; --i) {
				GB_serial_set_data_bit(_state.gb, (byte & (1 << i)) != 0);
			}
			_state.linkTicksRemain = LINK_TICKS_MAX;
		}

		applyButtons(_state);
		const int ticks = GB_run(_state.gb);
		if (_state.linkTicksRemain > 0) _state.linkTicksRemain -= ticks;
	}

	_state.serialFrame += audioFrames;
	updateAV(audioFrames);
}

void SameBoyPlug::updateMultiple(SameBoyPlug** plugs, size_t plugCount, size_t audioFrames) {
	SameBoyPlugState* st[MAX_SYSTEMS];
	for (size_t i = 0; i < plugCount; i++) {
		st[i] = plugs[i]->getState();
		st[i]->vblankOccurred = false;
		st[i]->audioBuffer.resize(audioFrames + AUDIO_CALLBACK_HEADROOM);
	}

	size_t complete = 0;
	while (complete != plugCount) {
		complete = 0;
		for (size_t i = 0; i < plugCount; i++) {
			SameBoyPlugState* s = st[i];

			if (s->currentAudioFrames < audioFrames) {
				applyButtons(*s);
				GB_run(s->gb);
			} else {
				complete++;
			}
		}
	}

	for (size_t i = 0; i < plugCount; i++) {
		plugs[i]->updateAV(audioFrames);
	}
}

void SameBoyPlug::disableRendering(bool disable) {
	GB_set_rendering_disabled(_state.gb, disable);
}

void SameBoyPlug::setRomData(DataBuffer<char>* data) {
	size_t size;
	uint16_t bank;
	void* rom = GB_get_direct_access(_state.gb, GB_DIRECT_ACCESS_ROM, &size, &bank);

	if (data && data->size() <= size) {
		memcpy(rom, data->data(), data->size());
		_state.isMgb = data->size() >= 0x137 && memcmp(data->data() + 0x134, "MGB", 3) == 0;
		setSettings(_settings);
	}
}

void SameBoyPlug::patchMemory(DirectAccessType::Enum memoryType, DataBuffer<char>* data, size_t offset) {
	size_t size;
	uint16_t bank;
	char* target = (char*)GB_get_direct_access(_state.gb, (GB_direct_access_t)memoryType, &size, &bank);

	if (offset + data->size() <= size) {
		memcpy(target + offset, data->data(), data->size());
	}
}

void SameBoyPlug::updateAV(size_t audioFrames) {
	_state.buttonFrame += audioFrames;
	const size_t sampleCount = audioFrames * 2;
	/*if (sampleCount > _audioScratchSize) {
		if (_audioScratch) {
			delete[] _audioScratch;
		}

		std::cout << "Resizing to: " << sampleCount * 2 << std::endl;
		_audioScratch = new int16_t[sampleCount * 2];
		_audioScratchSize = sampleCount;
	}*/

	if (_state.currentAudioFrames >= (size_t)audioFrames && _audioBuffer && _audioBuffer->data) {
		if (_resetSamples == 0) {
			SampleConverter::s16_to_f32(_audioBuffer->data->data(), (int16_t*)_state.audioBuffer.data(), sampleCount);
		} else {
			_audioBuffer->data->clear();
			_resetSamples = audioFrames >= _resetSamples ? 0 : _resetSamples - audioFrames;
		}

	} else {
		if (_audioBuffer && _audioBuffer->data) {
			_audioBuffer->data->clear();
		}
	}

	_state.currentAudioFrames = 0;

	if (_videoBuffer->data.get()) {
		if (_state.vblankOccurred) {
			memcpy(_videoBuffer->data.get(), _state.frameBuffer, FRAME_BUFFER_SIZE);
			if (_state.isMgb) {
				size_t size = 0;
				const auto* sprites = static_cast<const uint8_t*>(
					GB_get_direct_access(_state.gb, GB_DIRECT_ACCESS_OAM, &size, nullptr));
				const bool lcdOn = (GB_safe_read_memory(_state.gb, 0xff40) & 0x80) != 0;
				_videoBuffer->mgb = MgbDisplay::read(sprites, size, lcdOn, !_state.buttonQueue.empty());
			}
			_videoBuffer->hasData = true;
		}
	}
}

void SameBoyPlug::shutdown() {
	if (_state.gb) {
		GB_dealloc(_state.gb);
		_state.gb = nullptr;
	}

	if (_audioScratch) {
		delete[] _audioScratch;
		_audioScratch = nullptr;
		_audioScratchSize = 0;
	}
}
