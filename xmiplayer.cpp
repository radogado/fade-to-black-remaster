/*
 * Fade To Black engine rewrite - Portable TinySoundFont XMI Player
 * Works identically on Windows, Linux, macOS, and Emscripten (WebAssembly/WebAudio)
 */

#include <SDL.h>
#include <math.h>
#include <string>
#include <vector>
#include "resource.h"
#include "file.h"
#include "xmiplayer.h"

#define TSF_IMPLEMENTATION
#include "third_party/tsf.h"

struct XmiEvent {
	int deltaTime;
	uint8_t command;
	uint8_t param1;
	uint8_t param2;
};

static int compareXmiEvent(const void *p1, const void *p2) {
	const XmiEvent *event1 = (const XmiEvent *)p1;
	const XmiEvent *event2 = (const XmiEvent *)p2;
	return event1->deltaTime - event2->deltaTime;
}

struct XmiParser {

	enum {
		kMaxXmiEventsCount = 24576
	};

	XmiEvent _events[kMaxXmiEventsCount];
	int _eventsCount;
	int _ticks;

	const uint8_t *_data;
	int _dataOffset;
	int _dataSize;

	XmiParser() {
		memset(&_events, 0, sizeof(_events));
		_eventsCount = 0;
		_ticks = 0;
		_data = 0;
		_dataOffset = 0;
		_dataSize = 0;
	}

	uint32_t readVLQ() {
		uint32_t value = 0;
		for (int i = 0; i < 4 && _dataOffset < _dataSize; ++i) {
			const int b = _data[_dataOffset++];
			value = (value << 7) | (b & 0x7F);
			if (!(b & 0x80)) {
				break;
			}
		}
		return value;
	}

	bool readTag(const char *tag) {
		const size_t tagLen = strlen(tag);
		if (_dataOffset + (int)tagLen > _dataSize) {
			return false;
		}
		const bool matches = memcmp(_data + _dataOffset, tag, tagLen) == 0;
		if (!matches) {
			warning("XMI tag '%s' not found, offset 0x%x", tag, _dataOffset);
		}
		_dataOffset += (int)tagLen;
		return matches;
	}

	void parseXmi_TIMB(int len) {
		const int timbresCount = READ_LE_UINT16(_data + _dataOffset); _dataOffset += 2;
		for (int i = 0; i < timbresCount; ++i) {
			_dataOffset += 2;
		}
		(void)len;
	}

	void parseXmi_EVNT(int len) {
		const int endOffset = _dataOffset + len;
		while (_dataOffset < endOffset && _dataOffset < _dataSize) {
			int intervalCounter = 0;
			int b = _data[_dataOffset++];
			while ((b & 0x80) == 0) {
				intervalCounter += b;
				if (_dataOffset >= endOffset || _dataOffset >= _dataSize) {
					return;
				}
				b = _data[_dataOffset++];
			}
			_ticks += intervalCounter;
			const int command = b;
			debug(kDebug_XMIDI, "delta %d event 0x%x (cmd 0x%x channel 0x%x)", intervalCounter, command, command >> 4, command & 15);
			if (_eventsCount >= kMaxXmiEventsCount) {
				warning("Maximum number of MIDI events, count %d", _eventsCount);
				return;
			}
			XmiEvent *event = &_events[_eventsCount++];
			event->deltaTime = _ticks;
			event->command = (uint8_t)command;
			switch (command & 0xF0) {
			case 0x80: // NoteOff
				event->param1 = _data[_dataOffset++];
				event->param2 = _data[_dataOffset++];
				break;
			case 0x90: // NoteOn with XMI duration VLQ
				event->param1 = _data[_dataOffset++];
				event->param2 = _data[_dataOffset++];
				{
					const int interval = readVLQ();
					if (_eventsCount >= kMaxXmiEventsCount) {
						warning("Maximum number of MIDI events, count %d", _eventsCount);
						return;
					}
					XmiEvent *eventNoteOff = &_events[_eventsCount++];
					eventNoteOff->deltaTime = _ticks + interval;
					eventNoteOff->command = (uint8_t)(0x80 | (command & 0xF));
					eventNoteOff->param1 = event->param1;
					eventNoteOff->param2 = 0;
				}
				break;
			case 0xB0: // ControlChange
				event->param1 = _data[_dataOffset++];
				event->param2 = _data[_dataOffset++];
				break;
			case 0xC0: // ProgramChange
				event->param1 = _data[_dataOffset++];
				event->param2 = 0;
				break;
			case 0xE0: // PitchWheel
				event->param1 = _data[_dataOffset++];
				event->param2 = _data[_dataOffset++];
				break;
			case 0xF0: // SysEx / Meta
				if ((command & 0xF) == 0xF) {
					const int type = _data[_dataOffset++];
					const int metaLen = readVLQ();
					if (type == 0x2F) { // EndOfTrack
						return;
					}
					_dataOffset += metaLen;
					break;
				}
				// fall-through
			default:
				warning("Unhandled XMI command 0x%x offset 0x%x", command, _dataOffset);
				break;
			}
		}
	}

	enum {
		kStage_INFO,
		kStage_CAT
	};

	int parseXmiTags(int stage) {
		char tag[4];
		memcpy(tag, _data + _dataOffset, sizeof(tag)); _dataOffset += sizeof(tag);
		const int len = READ_BE_UINT32(_data + _dataOffset); _dataOffset += 4;
		switch (stage) {
		case kStage_INFO:
			if (memcmp(tag, "INFO", 4) == 0) {
				_dataOffset += len;
				break;
			}
			// fall-through
		case kStage_CAT:
			if (memcmp(tag, "TIMB", 4) == 0) {
				parseXmi_TIMB(len);
				break;
			}
			if (memcmp(tag, "EVNT", 4) == 0) {
				parseXmi_EVNT(len);
				qsort(_events, _eventsCount, sizeof(XmiEvent), compareXmiEvent);
				break;
			}
			// fall-through
		default:
			_dataOffset += len;
			break;
		}
		return 8 + len;
	}

	void loadXmi(const uint8_t *data, int dataSize) {
		_data = data;
		_dataOffset = 0;
		_dataSize = dataSize;

		_eventsCount = 0;
		_ticks = 0;

		if (!readTag("FORM")) return;
		int formLen = READ_BE_UINT32(_data + _dataOffset); _dataOffset += 4;
		int offset = 0;
		if (!readTag("XDIR")) return;
		offset += 4;
		while (offset < formLen && _dataOffset < _dataSize) {
			offset += parseXmiTags(kStage_INFO);
		}
		if (!readTag("CAT ")) return;
		const int catLen = READ_BE_UINT32(_data + _dataOffset); _dataOffset += 4;
		offset = 0;
		if (!readTag("XMID")) return;
		offset += 4;
		while (offset < catLen && _dataOffset < _dataSize) {
			if (!readTag("FORM")) break;
			formLen = READ_BE_UINT32(_data + _dataOffset); _dataOffset += 4;
			if (!readTag("XMID")) break;
			int offset2 = 4;
			while (offset2 < formLen && _dataOffset < _dataSize) {
				offset2 += parseXmiTags(kStage_CAT);
			}
			offset += formLen + 8;
		}
	}
};

struct XmiPlayer_TinySoundFont : XmiPlayer {

	std::string _sf2Path;
	XmiParser _xmiParser;
	tsf *_synth;

	int _rate;
	float _gainDb;
	int _samplesPerTick;
	int _tickDuration;

	int _samplesLeft;
	int _currentTick;
	int _currentXmiEvent;
	bool _loaded;

	explicit XmiPlayer_TinySoundFont(const char *sf2)
		: _sf2Path(sf2 ? sf2 : ""), _synth(nullptr), _rate(22050), _gainDb(-4.0f),
		  _samplesPerTick(0), _tickDuration(0), _samplesLeft(0), _currentTick(0),
		  _currentXmiEvent(0), _loaded(false) {
	}

	~XmiPlayer_TinySoundFont() override {
		if (_synth) {
			tsf_close(_synth);
			_synth = nullptr;
		}
	}

	void tryLoadSoundFont() {
		if (_synth) {
			tsf_close(_synth);
			_synth = nullptr;
		}
		std::vector<std::string> candidates;
		if (!_sf2Path.empty()) {
			candidates.push_back(_sf2Path);
		}
		if (g_fileDataPath) {
			candidates.push_back(std::string(g_fileDataPath) + "/soundfont.sf2");
		}
		if (g_fileSavePath) {
			candidates.push_back(std::string(g_fileSavePath) + "/soundfont.sf2");
		}
#ifndef __EMSCRIPTEN__
		if (char *base = SDL_GetBasePath()) {
			candidates.push_back(std::string(base) + "soundfont.sf2");
			candidates.push_back(std::string(base) + "../assets/soundfont.sf2");
			SDL_free(base);
		}
#endif
		candidates.push_back("soundfont.sf2");

		for (const std::string &path : candidates) {
			_synth = tsf_load_filename(path.c_str());
			if (_synth) {
				debug(kDebug_INFO, "Loaded SoundFont '%s'", path.c_str());
				tsf_set_output(_synth, TSF_STEREO_INTERLEAVED, _rate, _gainDb);
				tsf_channel_set_bank_preset(_synth, 9, 128, 0); // GM percussion channel
				return;
			}
		}
		if (!_sf2Path.empty()) {
			warning("Failed to load SoundFont '%s'", _sf2Path.c_str());
		} else {
			debug(kDebug_INFO, "No .sf2 SoundFont found (music muted until a .sf2 is provided via --soundfont or soundfont.sf2)");
		}
	}

	void setRate(int rate) override {
		_rate = rate > 0 ? rate : 22050;
		_samplesPerTick = _rate / 120;
		_tickDuration = 500000 / 60;
		tryLoadSoundFont();
	}

	void setVolume(int volume) override {
		if (volume <= 0) {
			_gainDb = -100.0f;
		} else {
			const float linear = (volume / 255.0f) * 0.75f;
			_gainDb = 20.0f * log10f(linear > 0.0001f ? linear : 0.0001f);
		}
		if (_synth) {
			tsf_set_output(_synth, TSF_STEREO_INTERLEAVED, _rate, _gainDb);
		}
	}

	void load(const uint8_t *data, int size) override {
		_xmiParser.loadXmi(data, size);
		_samplesLeft = 0;
		_currentTick = 0;
		_currentXmiEvent = 0;
		_loaded = (_xmiParser._eventsCount > 0);
		if (_synth) {
			tsf_reset(_synth);
			tsf_channel_set_bank_preset(_synth, 9, 128, 0);
		}
	}

	void unload() override {
		_loaded = false;
		if (_synth) {
			tsf_note_off_all(_synth);
		}
	}

	void pauseNotes() override {
		if (_synth) {
			tsf_note_off_all(_synth);
		}
	}

	void handleTick() {
		if (!_synth || !_loaded) {
			return;
		}
		const int nextTick = _currentTick + _tickDuration;
		while (_currentXmiEvent < _xmiParser._eventsCount && _xmiParser._events[_currentXmiEvent].deltaTime * _tickDuration < nextTick) {
			const XmiEvent *event = &_xmiParser._events[_currentXmiEvent];
			++_currentXmiEvent;
			const int channel = event->command & 0xF;
			switch (event->command & 0xF0) {
			case 0x80:
				tsf_channel_note_off(_synth, channel, event->param1);
				break;
			case 0x90:
				if (event->param2 == 0) {
					tsf_channel_note_off(_synth, channel, event->param1);
				} else {
					tsf_channel_note_on(_synth, channel, event->param1, event->param2 / 127.0f);
				}
				break;
			case 0xB0:
				tsf_channel_midi_control(_synth, channel, event->param1, event->param2);
				break;
			case 0xC0:
				tsf_channel_set_presetnumber(_synth, channel, event->param1, channel == 9);
				break;
			case 0xE0:
				tsf_channel_set_pitchwheel(_synth, channel, (event->param2 << 7) | event->param1);
				break;
			}
		}
		if (_currentXmiEvent >= _xmiParser._eventsCount) {
			_currentXmiEvent = 0;
			_currentTick = 0;
		}
	}

	void readSamples(int16_t *buf, int len) override {
		if (!_synth || !_loaded || _samplesPerTick <= 0 || _gainDb <= -99.0f) {
			return;
		}
		len /= 2; // stereo sample frames
		int16_t *buffer = buf;
		while (len > 0) {
			if (_samplesLeft == 0) {
				handleTick();
				_currentTick += _tickDuration;
				_samplesLeft = _samplesPerTick;
			}
			const int count = MIN(_samplesLeft, len);
			tsf_render_short(_synth, buffer, count, 1); // mix/accumulate into existing buffer
			buffer += count * 2;
			_samplesLeft -= count;
			len -= count;
		}
	}
};

XmiPlayer *XmiPlayer_TinySoundFont_create(const char *sfPath) {
	return new XmiPlayer_TinySoundFont(sfPath);
}
