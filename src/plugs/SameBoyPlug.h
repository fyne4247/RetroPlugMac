#pragma once

#include "MgbNoteEdges.h"
#include <cstdint>
#include <vector>
#include <queue>
#include <deque>

#include "retroplug/Messages.h"

struct GB_gameboy_s;
typedef struct GB_gameboy_s GB_gameboy_t;

const size_t PIXEL_WIDTH = 160;
const size_t PIXEL_HEIGHT = 144;
const size_t PIXEL_COUNT = (PIXEL_WIDTH * PIXEL_HEIGHT);
const size_t FRAME_BUFFER_SIZE = (PIXEL_COUNT * 4);
const size_t AUDIO_CALLBACK_HEADROOM = 16;

class SameBoyPlug;
using SameBoyPlugPtr = std::shared_ptr<SameBoyPlug>;

struct SameBoyPlugDesc {
	std::string romName;
};

struct OffsetButton {
	uint64_t frame;
	int button;
	bool down;
};

struct OffsetByte {
	uint64_t frame;
	uint8_t byte;
};

struct GameboySample {
	int16_t left;
	int16_t right;
};

struct DirectAccessType {
	enum Enum {
		Rom,
		Ram,
		CartRam,
		Vram,
		Hram,
		Io,
		BootRom,
		Oam,
		Bgp,
		Obp,
		Ie
	};
};

struct SameBoyPlugState {
	GB_gameboy_t* gb = nullptr;
	char frameBuffer[FRAME_BUFFER_SIZE];
	std::vector<GameboySample> audioBuffer;
	size_t currentAudioFrames = 0;
	std::queue<OffsetButton> buttonQueue;
	uint64_t buttonFrame = 0;
	uint64_t nextButtonFrame = 0;
	std::deque<OffsetByte> serialQueue;
	uint64_t serialFrame = 0;
	bool vblankOccurred = false;
	int linkTicksRemain = 0;

	GameboyModel model = GameboyModel::Auto;
	bool fastBoot = false;
	unsigned bootPadWrites = 0;

	int processTicks = 0;

	std::vector<SameBoyPlugState*> linkTargets;

	bool bitToSend = true;
	MgbNoteEdges noteEdges{};
	bool isMgb = false;
};

class SameBoyPlug {
private:
	SameBoyPlugState _state;

	SameBoyPlugDesc _desc;
	SameBoySettings _settings;

	size_t _resetSamples = 0;

	double _sampleRate = 48000;

	Dimension2 _dimensions;
	VideoBuffer* _videoBuffer;
	NodeAudioBuffer* _audioBuffer;

	int16_t* _audioScratch = nullptr;
	size_t _audioScratchSize = 0;

	uint64_t _sramHash = 0;

public:
	SameBoyPlug();
	~SameBoyPlug() { shutdown(); }

	bool sramHasChanged() {
		uint64_t hash = hashSram();
		if (hash != _sramHash) {
			_sramHash = hash;
			return true;
		}

		return false;
	}

	const SameBoyPlugDesc& getDesc() const { return _desc; }

	void setDesc(const SameBoyPlugDesc& desc) { _desc = desc; }

	void pressButtons(const StreamButtonPress* presses, size_t pressCount);

	void loadRom(const char* data, size_t size, const SameBoySettings& settings, bool fastBoot);

	// Call only on a newly prepared cartridge, before attaching it to audio.
	void finishMgbBoot();

	bool watchRom() const { return false; }

	Dimension2 getDimensions() const { return _dimensions; }

	SameBoyPlugState* getState() { return &_state; }

	void setBuffers(VideoBuffer* video, NodeAudioBuffer* audio) {
		_videoBuffer = video;
		_audioBuffer = audio;
	}

	const SameBoySettings& getSettings() const { return _settings; }

	void setSettings(const SameBoySettings& settings);

	void reset(GameboyModel model, bool fast);

	bool active() const { return _state.gb != nullptr; }

	void setSampleRate(double sampleRate);

	void sendSerialByte(int offset, int byte);

	size_t saveStateSize();

	size_t sramSize();

	bool saveSram(char* data, size_t size);

	DataBuffer<char> getSramData();

	uint64_t hashSram(size_t start = 0, size_t size = 0);

	bool loadSram(const char* data, size_t size, bool reset);

	bool clearBattery(bool reset);

	size_t saveState(char* target, size_t size);

	bool loadState(const char* source, size_t size);

	void setSetting(const std::string& name, int value);

	void setLinkTargets(std::vector<SameBoyPlugPtr> linkTargets);

	void update(size_t audioFrames);

	void updateMultiple(SameBoyPlug** plugs, size_t plugCount, size_t audioFrames);

	void shutdown();

	void disableRendering(bool disable);

	void setRomData(DataBuffer<char>* data);

	void patchMemory(DirectAccessType::Enum memoryType, DataBuffer<char>* data, size_t offset = 0);

private:
	void updateAV(size_t audioFrames);

	void init(GameboyModel model);
};
