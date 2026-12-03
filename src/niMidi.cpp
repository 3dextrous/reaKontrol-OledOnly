/*
 * ReaKontrol
 * Support for MIDI protocol used by Komplete Kontrol S-series MK2/3, A-series
 * and M-Series
 * Author: James Teh <jamie@jantrid.net>
 * Copyright 2018-2026 James Teh
 * License: GNU General Public License version 2.0
 */
#include <algorithm>
#include <string>
#include <sstream>
#include <vector>
#include <WDL/db2val.h>
#include <cstring>
#include "fxMap.h"
#include "reaKontrol.h"
using namespace std;
const unsigned char MIDI_CC = 0xBF;
const unsigned char MIDI_SYSEX_BEGIN[] = {
	0xF0, 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00};
const unsigned char MIDI_SYSEX_END = 0xF7;
const unsigned char CMD_HELLO = 0x01;
const unsigned char CMD_GOODBYE = 0x02;
const unsigned char CMD_SURFACE_CONFIG = 0x03;
const unsigned char CMD_BANK_MAPPING = 0x05;
const unsigned char CMD_USE_SYSEX_PARAM = 0x06;
const unsigned char CMD_PLAY = 0x10;
const unsigned char CMD_RESTART = 0x11;
const unsigned char CMD_REC = 0x12;
const unsigned char CMD_COUNT = 0x13;
const unsigned char CMD_STOP = 0x14;
const unsigned char CMD_CLEAR = 0x15;
const unsigned char CMD_LOOP = 0x16;
const unsigned char CMD_METRO = 0x17;
const unsigned char CMD_TEMPO = 0x18;
const unsigned char CMD_SET_TEMPO = 0x19;
const unsigned char CMD_UNDO = 0x20;
const unsigned char CMD_REDO = 0x21;
const unsigned char CMD_QUANTIZE = 0x22;
const unsigned char CMD_AUTO = 0x23;
const unsigned char CMD_NAV_TRACKS = 0x30;
const unsigned char CMD_NAV_BANKS = 0x31;
const unsigned char CMD_NAV_CLIPS = 0x32;
const unsigned char CMD_NAV_SCENES = 0x33;
const unsigned char CMD_MOVE_TRANSPORT = 0x34;
const unsigned char CMD_MOVE_LOOP = 0x35;
const unsigned char CMD_NAV_PRESET = 0x36;
const unsigned char CMD_TRACK_AVAIL = 0x40;
const unsigned char CMD_SEL_TRACK_PARAMS_CHANGED = 0x41;
const unsigned char CMD_TRACK_SELECTED = 0x42;
const unsigned char CMD_TRACK_MUTED = 0x43;
const unsigned char CMD_TRACK_SOLOED = 0x44;
const unsigned char CMD_TRACK_ARMED = 0x45;
const unsigned char CMD_TRACK_VOLUME_TEXT = 0x46;
const unsigned char CMD_TRACK_PAN_TEXT = 0x47;
const unsigned char CMD_TRACK_NAME = 0x48;
const unsigned char CMD_TRACK_VU = 0x49;
const unsigned char CMD_KNOB_VOLUME0 = 0x50;
const unsigned char CMD_KNOB_VOLUME1 = 0x51;
const unsigned char CMD_KNOB_VOLUME2 = 0x52;
const unsigned char CMD_KNOB_VOLUME3 = 0x53;
const unsigned char CMD_KNOB_VOLUME4 = 0x54;
const unsigned char CMD_KNOB_VOLUME5 = 0x55;
const unsigned char CMD_KNOB_VOLUME6 = 0x56;
const unsigned char CMD_KNOB_VOLUME7 = 0x57;
const unsigned char CMD_KNOB_PAN0 = 0x58;
const unsigned char CMD_KNOB_PAN1 = 0x59;
const unsigned char CMD_KNOB_PAN2 = 0x5a;
const unsigned char CMD_KNOB_PAN3 = 0x5b;
const unsigned char CMD_KNOB_PAN4 = 0x5c;
const unsigned char CMD_KNOB_PAN5 = 0x5d;
const unsigned char CMD_KNOB_PAN6 = 0x5e;
const unsigned char CMD_KNOB_PAN7 = 0x5f;
const unsigned char CMD_PLAY_CLIP = 0x60;
const unsigned char CMD_CHANGE_VOLUME = 0x64;
const unsigned char CMD_CHANGE_PAN = 0x65;
const unsigned char CMD_TOGGLE_MUTE = 0x66;
const unsigned char CMD_TOGGLE_SOLO = 0x67;
const unsigned char CMD_KNOB_PARAM0 = 0x70;
const unsigned char CMD_KNOB_PARAM1 = 0x71;
const unsigned char CMD_KNOB_PARAM2 = 0x72;
const unsigned char CMD_KNOB_PARAM3 = 0x73;
const unsigned char CMD_KNOB_PARAM4 = 0x74;
const unsigned char CMD_KNOB_PARAM5 = 0x75;
const unsigned char CMD_KNOB_PARAM6 = 0x76;
const unsigned char CMD_KNOB_PARAM7 = 0x77;
const unsigned char CMD_SELECT_PLUGIN = 0x70;
const unsigned char CMD_PLUGIN_NAMES = 0x71;
const unsigned char CMD_PARAM_NAME = 0x72;
const unsigned char CMD_PARAM_VALUE_TEXT = 0x73;
const unsigned char CMD_PARAM_PAGE = 0x74;
const unsigned char CMD_PARAM_SECTION = 0x75;
const unsigned char CMD_PRESET_NAME = 0x76;
const unsigned char CMD_PARAM_HIGH_RES = 0x7F;
const unsigned char TRTYPE_UNSPEC = 1;
const unsigned char PARAM_VIS_UNIPOLAR = 0;
const unsigned char PARAM_VIS_BIPOLAR = 1;
const unsigned char PARAM_VIS_SWITCH = 2;
const unsigned char PARAM_VIS_DISCRETE = 3;
const unsigned char PARAM_GROUP_VOLUME = 0;
const unsigned char PARAM_GROUP_PAN = 1;
const unsigned char PARAM_GROUP_PLUGIN = 2;
const double CC_PAN_SCALE_FACTOR = 127 * 8;
constexpr double TEN_NS_IN_SEC = 10e-9;
// Convert a signed 7 bit MIDI value to a signed char.
// That is, convertSignedMidiValue(127) will return -1.
signed char convertSignedMidiValue(unsigned char value) {
	if (value <= 63) {
		return value;
	}
	return value - 128;
}
unsigned char volToCc(double volume) {
	// Based on:
	// https://github.com/justinfrankel/reaper-sdk/blob/cde283eea2d82e19e473062649a95dc0e799fe37/reaper-plugins/reaper_csurf/csurf_01X.cpp#LL286
	// CC values range from 0 to 127. DB2SLIDER returns a value from 0 to 1000.
	double val = DB2SLIDER(VAL2DB(volume)) * 127.0 / 1000.0;
	val = clamp(val, 0.0, 127.0);
	// Round >= 0.5 up to 1.
	return (unsigned char)(val + 0.5);
}
unsigned char panToCc(double pan) {
	// Based on:
	// https://github.com/justinfrankel/reaper-sdk/blob/cde283eea2d82e19e473062649a95dc0e799fe37/reaper-plugins/reaper_csurf/csurf_01X.cpp#LL295
	// Pan ranges from -1 to 1, so add 1 to give us a range of 0 to 2. Then
	// divide by 2 to give us a fraction of 1. Finally, CC values range from 0 to
	// 127, so multiply to scale accordingly.
	double val = (pan + 1.0) / 2.0 * 127.0;
	val = clamp(val, 0.0, 127.0);
	// Round >= 0.5 up to 1.
	return (unsigned char)(val + 0.5);
}
class NiMidiSurface: public BaseSurface {
	public:
	NiMidiSurface(int inDev, int outDev)
	: BaseSurface(inDev, outDev) {
		log("sending hello");
		this->_sendCc(CMD_HELLO, 4);
	}
	virtual ~NiMidiSurface() {
		this->_sendCc(CMD_GOODBYE, 0);
	}
	virtual const char* GetTypeString() override {
		return "KompleteKontrolNiMidi";
	}
	virtual const char* GetDescString() override {
		return "Komplete Kontrol S-series Mk2/A-series/M-series";
	}
	virtual void SetPlayState(bool play, bool pause, bool rec) override {
		// Update transport button lights
		this->_sendCc(CMD_REC, rec ? 1 : 0);
		if (pause) {
			// since there is no Pause button on KK we indicate it with both Play and Stop lit
			this->_sendCc(CMD_PLAY, 1);
			this->_sendCc(CMD_STOP, 1);
		} else if (play) {
			this->_sendCc(CMD_PLAY, 1);
			this->_sendCc(CMD_STOP, 0);
		} else {
			this->_sendCc(CMD_PLAY, 0);
			this->_sendCc(CMD_STOP, 1);
		}
	}
	virtual void SetRepeatState(bool rep) override {
		// Update repeat (aka loop) button light
		this->_sendCc(CMD_LOOP, rep ? 1 : 0);
	}
	void SetSurfaceSelected(MediaTrack* track, bool selected) final {
		if (!selected) {
			return;
		}
		this->_lastSelectedTrack = track;
		int id = CSurf_TrackToID(track, false);
		// Always refresh OLED to show only the selected track (works for track ID 1+)
		this->_onTrackBankChange();
		if (!this->_isUsingMixerForFx()) {
			this->_sendSysex(CMD_TRACK_SELECTED, 1, 0);
		}
		const string kkInstance = getKkInstanceName(track);
		this->_sendSysex(CMD_SEL_TRACK_PARAMS_CHANGED, 0, 0, kkInstance);
		this->_initFx();
		if (!this->_isUsingMixerForFx()) {
			int trackLights = 0;
			// Allow previous light even for first regular track if desired, but keep original logic
			if (id > 1) {
				trackLights |= 1;
			}
			if (id < CSurf_NumTracks(false)) {
				trackLights |= 1 << 1;
			}
			this->_sendCc(CMD_NAV_TRACKS, trackLights);
		}
	}
	void SetTrackListChange() final {
		this->_onTrackBankChange();
	}
	void SetSurfaceVolume(MediaTrack* track, double volume) final {
		if (this->_isUsingMixerForFx()) {
			return;
		}
		if (track != this->_lastSelectedTrack) {
			return;
		}
		const int numInBank = 0;
		char volText[64];
		mkvolstr(volText, volume);
		this->_sendSysex(CMD_TRACK_VOLUME_TEXT, 0, numInBank, volText);
		this->_sendCc(CMD_KNOB_VOLUME0 + numInBank, volToCc(volume));
	}
	void SetSurfacePan(MediaTrack* track, double pan) final {
		if (this->_isUsingMixerForFx()) {
			return;
		}
		if (track != this->_lastSelectedTrack) {
			return;
		}
		const int numInBank = 0;
		char panText[64];
		mkpanstr(panText, pan);
		this->_sendSysex(CMD_TRACK_PAN_TEXT, 0, numInBank, panText);
		this->_sendCc(CMD_KNOB_PAN0 + numInBank, panToCc(pan));
	}
	void SetSurfaceMute(MediaTrack *track, bool mute) final {
		if (this->_isUsingMixerForFx()) {
			return;
		}
		if (track != this->_lastSelectedTrack) {
			return;
		}
		const int numInBank = 0;
		this->_sendSysex(CMD_TRACK_MUTED, mute ? 1 : 0, numInBank);
	}
	void SetSurfaceSolo(MediaTrack *track, bool solo) final {
		if (this->_isUsingMixerForFx()) {
			return;
		}
		if (track != this->_lastSelectedTrack) {
			return;
		}
		const int numInBank = 0;
		this->_sendSysex(CMD_TRACK_SOLOED, solo ? 1 : 0, numInBank);
	}
	int Extended(int call, void* parm1, void* parm2, void* parm3) final {
		if (call == CSURF_EXT_SETFXPARAM) {
			if (this->_protocolVersion < 4 && !this->_isUsingMixerForFx()) {
				return 0;
			}
			auto track = (MediaTrack*)parm1;
			if (track != this->_lastSelectedTrack) {
				return 0;
			}
			int fx = *(int*)parm2 >> 16;
			if (fx != this->_selectedFx) {
				return 0;
			}
			int param = *(int*)parm2 & 0xFFFF;
			const int mp = this->_fxMap.getMapParam(param);
			if (mp < this->_fxBankStart || mp >= this->_fxBankStart + BANK_NUM_SLOTS) {
				return 0;
			}
			double normVal = *(double*)parm3;
			const int numInBank = mp - this->_fxBankStart;
			this->_fxParamValueChanged(param, numInBank, normVal);
		} else if (call == CSURF_EXT_SETFXCHANGE) {
			auto track = (MediaTrack*)parm1;
			if (track == this->_lastSelectedTrack) {
				this->_initFx();
			}
		} else if (call == CSURF_EXT_SETBPMANDPLAYRATE) {
			if (this->_protocolVersion < 4 || !parm1) {
				return 0;
			}
			double bpm = *(double*)parm1;
			int kTempo = 60 / bpm / TEN_NS_IN_SEC;
			unsigned char data[5];
			for (int b = 0; b < 5; ++b) {
				data[b] = (kTempo >> (b * 7)) & 0x7F;
			}
			this->_sendSysex(CMD_SET_TEMPO, 0, 0, string((char*)data, sizeof(data)));
		}
		return 0;
	}
	protected:
	void _onMidiEvent(MIDI_event_t* event) override {
		if (event->midi_message[0] == MIDI_SYSEX_BEGIN[0]) {
			const unsigned char* data = event->midi_message + sizeof(MIDI_SYSEX_BEGIN);
			const unsigned char command = *data;
			++data;
			const unsigned char value = *data;
			++data;
			const unsigned char index = *data;
			++data;
			int infoSize = event->size - sizeof(MIDI_SYSEX_BEGIN) - 4;
			switch (command) {
				case CMD_SET_TEMPO: {
					int kTempo = 0;
					for (size_t b = 0; b < 5; ++b) {
						kTempo += data[b] << (b * 7);
					}
					const double bpm = 60 / (kTempo * TEN_NS_IN_SEC);
					CSurf_OnTempoChange(bpm);
					break;
				}
				case CMD_SELECT_PLUGIN:
					this->_selectFx(index, data, infoSize);
					break;
				case CMD_PARAM_HIGH_RES:
					this->_changeParamHighRes(value, index, data[0], data[1]);
					break;
				default:
					log("Unhandled MIDI sysex command " << showbase << hex
						<< (int)command << " " << (int)value << " " << (int)index);
					break;
			}
			return;
		}
		if (event->midi_message[0] != MIDI_CC) {
			return;
		}
		unsigned char& command = event->midi_message[1];
		unsigned char& value = event->midi_message[2];
		switch (command) {
			case CMD_HELLO:
				this->_protocolVersion = value;
				log("received hello ack, protocol version " << this->_protocolVersion);
				this->_sendCc(CMD_QUANTIZE, 1);
				this->_sendCc(CMD_TEMPO, 1);
				this->_sendCc(CMD_NAV_CLIPS, 3);
				this->_sendSysex(CMD_SURFACE_CONFIG, 1, 0, "track_orientation");
				this->_onTrackBankChange();
				if (this->_protocolVersion >= 4) {
					this->_sendCc(CMD_USE_SYSEX_PARAM, 1);
				}
				break;
			case CMD_BANK_MAPPING:
				this->_isBankNavForTracks = value == 0;
				break;
			case CMD_PLAY:
			case CMD_RESTART:
			case CMD_REC:
			case CMD_COUNT:
			case CMD_STOP:
			case CMD_PLAY_CLIP:
			case CMD_LOOP:
			case CMD_METRO:
			case CMD_TEMPO:
			case CMD_UNDO:
 			 Main_OnCommand(40029, 0); // Edit: Undo
 			 break;
			case CMD_REDO:
			  Main_OnCommand(40030, 0); // Edit: Redo
			  break;
			case CMD_QUANTIZE:
			case CMD_NAV_TRACKS:
			case CMD_NAV_BANKS:
			case CMD_NAV_CLIPS:
			case CMD_MOVE_TRANSPORT:
			case CMD_NAV_PRESET:
			case CMD_TRACK_SELECTED:
			case CMD_TRACK_MUTED:
			case CMD_TRACK_SOLOED:
			case CMD_KNOB_VOLUME0:
			case CMD_KNOB_VOLUME1:
			case CMD_KNOB_VOLUME2:
			case CMD_KNOB_VOLUME3:
			case CMD_KNOB_VOLUME4:
			case CMD_KNOB_VOLUME5:
			case CMD_KNOB_VOLUME6:
			case CMD_KNOB_VOLUME7:
			case CMD_KNOB_PAN0:
			case CMD_KNOB_PAN1:
			case CMD_KNOB_PAN2:
			case CMD_KNOB_PAN3:
			case CMD_KNOB_PAN4:
			case CMD_KNOB_PAN5:
			case CMD_KNOB_PAN6:
			case CMD_KNOB_PAN7:
			case CMD_CHANGE_VOLUME:
			case CMD_CHANGE_PAN:
			case CMD_TOGGLE_MUTE:
			case CMD_TOGGLE_SOLO:
				// Intentionally ignored – OLED only
				break;
			default:
				log("Unhandled MIDI message " << showbase << hex
					<< (int)event->midi_message[0] << " "
					<< (int)event->midi_message[1] << " "
					<< (int)event->midi_message[2]);
				break;
		}
	}
	private:
	int _protocolVersion = 0;
	int _trackBankStart = 0;
	MediaTrack* _lastSelectedTrack = nullptr;
	bool _isBankNavForTracks = true;
	int _selectedFx = 0;
	int _fxBankStart = 0;
	int _lastChangedFxParam = -1;
	double _lastChangedFxParamValue = 0;
	FxMap _fxMap;
	int _suppressFxParam = -1;
	DWORD _suppressFxParamStartTime = 0;
	string _lastFxParamValueOsara;
	void _onTrackBankChange() {
		if (this->_isUsingMixerForFx()) {
			return;
		}
		// Always show only the currently selected track in slot 0
		// Works for first regular track (ID 1) and all others
		MediaTrack* track = this->_lastSelectedTrack;
		if (!track) {
			for (int i = 0; i < BANK_NUM_SLOTS; ++i) {
				this->_sendSysex(CMD_TRACK_AVAIL, 0, i);
			}
			return;
		}
		// Slot 0 = selected track (including track 1)
		this->_sendSysex(CMD_TRACK_AVAIL, TRTYPE_UNSPEC, 0);
		this->_sendSysex(CMD_TRACK_SELECTED, 1, 0);
		int soloState = *(int*)GetSetMediaTrackInfo(track, "I_SOLO", nullptr);
		this->_sendSysex(CMD_TRACK_SOLOED, (soloState == 0) ? 0 : 1, 0);
		bool muted = *(bool*)GetSetMediaTrackInfo(track, "B_MUTE", nullptr);
		this->_sendSysex(CMD_TRACK_MUTED, muted ? 1 : 0, 0);
		int armed = *(int*)GetSetMediaTrackInfo(track, "I_RECARM", nullptr);
		this->_sendSysex(CMD_TRACK_ARMED, armed, 0);
		double volume = *(double*)GetSetMediaTrackInfo(track, "D_VOL", nullptr);
		char volText[64];
		mkvolstr(volText, volume);
		this->_sendSysex(CMD_TRACK_VOLUME_TEXT, 0, 0, volText);
		double pan = *(double*)GetSetMediaTrackInfo(track, "D_PAN", nullptr);
		char panText[64];
		mkpanstr(panText, pan);
		this->_sendSysex(CMD_TRACK_PAN_TEXT, 0, 0, panText);
		const char* name = (char*)GetSetMediaTrackInfo(track, "P_NAME", nullptr);
		if (!name) {
			name = "";
		}
		this->_sendSysex(CMD_TRACK_NAME, 0, 0, name);
		this->_sendCc(CMD_KNOB_VOLUME0, volToCc(volume));
		this->_sendCc(CMD_KNOB_PAN0, panToCc(pan));
		// Clear the other 7 slots
		for (int i = 1; i < BANK_NUM_SLOTS; ++i) {
			this->_sendSysex(CMD_TRACK_AVAIL, 0, i);
		}
	}
	void _onTrackBankSelect(signed char value) {
		// No-op in single-track OLED mode
	}
	void _onNavigateTracks(bool next) {
		int id = CSurf_TrackToID(this->_lastSelectedTrack, false);
		if (next) {
			++id;
		} else {
			--id;
			if (id <= 0) {
				return; // Don't go to master
			}
		}
		MediaTrack* track = CSurf_TrackFromID(id, false);
		if (track) {
			SetOnlyTrackSelected(track);
		}
	}
	void _sendCc(unsigned char command, unsigned char value) {
		if (this->_midiOut) {
			this->_midiOut->Send(MIDI_CC, command, value, -1);
		}
	}
	void _sendSysex(unsigned char command, unsigned char value,
		unsigned char track, const string& info = ""
	) {
		if (!this->_midiOut) {
			return;
		}
		int length = sizeof(MIDI_SYSEX_BEGIN)
			+ 3
			+ info.length()
			+ sizeof(MIDI_SYSEX_END);
		MIDI_event_t* event = (MIDI_event_t*)new unsigned char[
			sizeof(MIDI_event_t) - 4 + length];
		event->frame_offset = 0;
		event->size = length;
		memcpy(event->midi_message, MIDI_SYSEX_BEGIN,
			sizeof(MIDI_SYSEX_BEGIN));
		int messagePos = sizeof(MIDI_SYSEX_BEGIN);
		event->midi_message[messagePos++] = command;
		event->midi_message[messagePos++] = value;
		event->midi_message[messagePos++] = track;
		memcpy(event->midi_message + messagePos, info.c_str(), info.length());
		messagePos += info.length();
		event->midi_message[messagePos++] = MIDI_SYSEX_END;
		this->_midiOut->SendMsg(event, -1);
		delete event;
	}
	int _getNumInBank(MediaTrack* track) {
		if (track == this->_lastSelectedTrack) {
			return 0;
		}
		return -1;
	}
	MediaTrack* _getTrackFromNumInBank(unsigned char numInBank) {
		if (numInBank == 0) {
			return this->_lastSelectedTrack;
		}
		return nullptr;
	}
	void _initFx() {
		if (this->_protocolVersion >= 4) {
			this->_sendPluginNames();
		}
		this->_selectedFx = 0;
		this->_fxChanged(/* shouldOutputOsaraMessage */ false);
	}
	void _sendPluginNames() {
		ostringstream s;
		auto addContainer = [&s, this](int parentFx, auto&& addContainer) -> void {
			s << "{\"n\":\"";
			const string name = FxMap::getMapNameFor(this->_lastSelectedTrack, parentFx);
			for (char n : name) {
				if (n == '"') {
					s << "\\";
				}
				s << n;
			}
			s << "\",\"c\":[";
			for (int c = 0; ; ++c) {
				int childFx = this->_getChildFx(parentFx, c);
				if (childFx == -1) {
					s << "]}";
					break;
				}
				if (c > 0) {
					s << ",";
				}
				addContainer(childFx, addContainer);
			}
		};
		int count = TrackFX_GetCount(this->_lastSelectedTrack);
		for (int f = 0; f < count; ++f) {
			if (s.tellp() > 0) {
				s << '\0';
			}
			if (this->_getChildFx(f, 0) != -1) {
				addContainer(f, addContainer);
			} else {
				s << FxMap::getMapNameFor(this->_lastSelectedTrack, f);
			}
		}
		this->_sendSysex(CMD_PLUGIN_NAMES, 0, 0, s.str());
	}
	void _fxChanged(bool shouldOutputOsaraMessage = true) {
		this->_fxMap = FxMap(this->_lastSelectedTrack, this->_selectedFx);
		if (this->_protocolVersion >= 4) {
			this->_sendSelectPlugin();
		} else if (shouldOutputOsaraMessage && osara_outputMessage) {
			osara_outputMessage(FxMap::getMapNameFor(this->_lastSelectedTrack,
				this->_selectedFx).c_str());
		}
		this->_fxBankStart = 0;
		this->_fxBankChanged(/* shouldOutputOsaraMessage */ false);
		if (this->_protocolVersion >= 4) {
			this->_fxPresetChanged();
		}
		this->_lastChangedFxParam = -1;
	}
	void _sendSelectPlugin() {
		vector<char> subIndexes;
		int fx = this->_selectedFx;
		for (; ;) {
			int parentFx = this->_getParentFx(fx);
			if (parentFx == -1) {
				break;
			}
			subIndexes.push_back(this->_getChildFxPos(parentFx, fx));
			fx = parentFx;
		}
		this->_sendSysex(CMD_SELECT_PLUGIN, 0, fx,
			string(subIndexes.rbegin(), subIndexes.rend()));
	}
	bool _isFxParamToggle(int param) {
		bool isToggle = false;
		TrackFX_GetParameterStepSizes(this->_lastSelectedTrack, this->_selectedFx,
			param, nullptr, nullptr, nullptr, &isToggle);
		if (!isToggle) {
			isToggle =
				param == TrackFX_GetParamFromIdent(this->_lastSelectedTrack,
					this->_selectedFx, ":bypass") ||
				param == TrackFX_GetParamFromIdent(this->_lastSelectedTrack,
					this->_selectedFx, ":delta");
		}
		return isToggle;
	}
	void _fxBankChanged(bool shouldOutputOsaraMessage = true) {
		const int count = this->_fxMap.getParamCount();
		int numPages = count / BANK_NUM_SLOTS;
		if (count % BANK_NUM_SLOTS) {
			++numPages;
		}
		const int page = this->_fxBankStart / BANK_NUM_SLOTS;
		const bool isMixer = this->_isUsingMixerForFx();
		if (isMixer) {
			int lights = 0;
			if (page > 0) {
				lights |= 1;
			}
			if (page + 1 < numPages) {
				lights |= 1 << 1;
			}
			this->_sendCc(CMD_NAV_BANKS, lights);
			if (shouldOutputOsaraMessage && osara_outputMessage) {
				ostringstream s;
				s << "page " << page + 1;
				string sections = this->_fxMap.getSectionsForPage(this->_fxBankStart);
				if (!sections.empty()) {
					s << " " << sections;
				}
				osara_outputMessage(s.str().c_str());
			}
		} else {
			this->_sendSysex(CMD_PARAM_PAGE, numPages, page);
		}
		const int bankEnd = min(this->_fxBankStart + BANK_NUM_SLOTS, count);
		int numInBank = 0;
		for (int mp = this->_fxBankStart; mp < bankEnd; ++mp, ++numInBank) {
			const int rp = this->_fxMap.getReaperParam(mp);
			if (rp == -1) {
				if (isMixer) {
					this->_sendSysex(CMD_TRACK_AVAIL, 0, numInBank);
				} else {
					this->_sendSysex(CMD_PARAM_NAME, PARAM_VIS_UNIPOLAR, numInBank);
				}
				continue;
			}
			const string name = this->_fxMap.getParamName(mp);
			if (isMixer) {
				this->_sendSysex(CMD_TRACK_AVAIL, TRTYPE_UNSPEC, numInBank);
				this->_sendSysex(CMD_TRACK_NAME, 0, numInBank, name);
				this->_sendSysex(CMD_TRACK_SELECTED, 0, numInBank);
				this->_sendSysex(CMD_TRACK_SOLOED, 0, numInBank);
				this->_sendSysex(CMD_TRACK_MUTED, 0, numInBank);
				this->_sendSysex(CMD_TRACK_ARMED, 0, numInBank);
			} else {
				const bool isToggle = this->_isFxParamToggle(rp);
				this->_sendSysex(CMD_PARAM_NAME,
					isToggle ? PARAM_VIS_SWITCH : PARAM_VIS_UNIPOLAR, numInBank, name);
				string section = this->_fxMap.getSection(mp);
				this->_sendSysex(CMD_PARAM_SECTION, 0, numInBank, section);
			}
			double val = TrackFX_GetParamNormalized(this->_lastSelectedTrack,
				this->_selectedFx, rp);
			this->_fxParamValueChanged(rp, numInBank, val);
		}
		for (; numInBank < BANK_NUM_SLOTS; ++numInBank) {
			if (isMixer) {
				this->_sendSysex(CMD_TRACK_AVAIL, 0, numInBank);
			} else {
				this->_sendSysex(CMD_PARAM_NAME, PARAM_VIS_UNIPOLAR, numInBank);
			}
		}
	}
	void _fxParamValueChanged(int param, int numInBank, double value) {
		const bool isMixer = this->_isUsingMixerForFx();
		unsigned char command = isMixer ? CMD_KNOB_VOLUME0 : CMD_KNOB_PARAM0;
		this->_sendCc(command + numInBank,127 * value); 
		char valText[100] = "";
		TrackFX_FormatParamValueNormalized(this->_lastSelectedTrack,
			this->_selectedFx, param, value, valText, sizeof(valText));
		command = isMixer ? CMD_TRACK_VOLUME_TEXT : CMD_PARAM_VALUE_TEXT;
		this->_sendSysex(command, 0, numInBank, valText);
		if (osara_outputMessage && isMixer && param == this->_lastChangedFxParam &&
				this->_lastFxParamValueOsara != valText) {
			osara_outputMessage(valText);
			this->_lastFxParamValueOsara = valText;
		}
	}
	void _navigateFxBanks(bool next) {
		int newBankStart = this->_fxBankStart;
		if (next) {
			newBankStart += BANK_NUM_SLOTS;
		} else {
			newBankStart -= BANK_NUM_SLOTS;
		}
		const int count = this->_fxMap.getParamCount();
		if (newBankStart < 0 || newBankStart >= count) {
			return;
		}
		this->_fxBankStart = newBankStart;
		this->_fxBankChanged();
	}
	void _changeFxParamValue(int numInBank, double change) {
		const int mp = this->_fxBankStart + numInBank;
		const int param = this->_fxMap.getReaperParam(mp);
		if (param == -1) {
			return;
		}
		if (osara_outputMessage && this->_isUsingMixerForFx()) {
			DWORD now = GetTickCount();
			if (param == this->_suppressFxParam) {
				constexpr DWORD SUPPRESS_DELAY = 200;
				if (now - this->_suppressFxParamStartTime < SUPPRESS_DELAY) {
					return;
				}
			} else {
				this->_suppressFxParam = param;
				this->_suppressFxParamStartTime = now;
				ostringstream s;
				s << this->_fxMap.getParamName(mp) << " ";
				double val = TrackFX_GetParamNormalized(this->_lastSelectedTrack,
					this->_selectedFx, param);
				char valText[100] = "";
				TrackFX_FormatParamValueNormalized(this->_lastSelectedTrack,
					this->_selectedFx, param, val, valText, sizeof(valText));
				if (valText[0]) {
					s << valText;
				} else {
					s << val;
				}
				osara_outputMessage(s.str().c_str());
				return;
			}
		}
		double val ;
		if (param == this->_lastChangedFxParam) {
			val = this->_lastChangedFxParamValue;
		} else {
			val = TrackFX_GetParamNormalized(this->_lastSelectedTrack,
				this->_selectedFx, param);
		}
		val += change * this->_fxMap.getParamMultiplier(mp);
		val = clamp(val, 0.0, 1.0);
		TrackFX_SetParamNormalized(this->_lastSelectedTrack, this->_selectedFx, param,
			val);
		this->_lastChangedFxParam = param;
		this->_lastChangedFxParamValue = val;
	}
	void _fxPresetChanged() {
		int presetCount = 0;
		const int preset = TrackFX_GetPresetIndex(this->_lastSelectedTrack,
			this->_selectedFx, &presetCount);
		if (presetCount == 0) {
			this->_sendCc(CMD_NAV_PRESET, 0);
			return;
		}
		int presetLights = 0;
		if (preset > 0) {
			presetLights |= 1;
		}
		if (preset < presetCount - 1) {
			presetLights |= 1 << 1;
		}
		this->_sendCc(CMD_NAV_PRESET, presetLights);
		char name[100] = "";
		TrackFX_GetPreset(this->_lastSelectedTrack, this->_selectedFx, name,
			sizeof(name));
		this->_sendSysex(CMD_PRESET_NAME, 0, 0, name);
	}
	int _getChildFx(int parentFx, int childNum) {
		ostringstream s;
		s << "container_item." << childNum;
		char val[12] = "";
		TrackFX_GetNamedConfigParm(this->_lastSelectedTrack, parentFx, s.str().c_str(),
			val, sizeof(val));
		return val[0] ? atoi(val) : -1;
	}
	void _selectFx(unsigned char topIndex, const unsigned char* subIndexes,
		int numSubIndexes
	) {
		int fx = topIndex;
		for (int depth = 0; depth < numSubIndexes; ++depth) {
			fx = this->_getChildFx(fx, subIndexes[depth]);
			if (fx == -1) {
				return;
			}
		}
		this->_selectedFx = fx;
		this->_fxChanged();
	}
	int _getParentFx(int childFx) {
		char val[12] = "";
		TrackFX_GetNamedConfigParm(this->_lastSelectedTrack, childFx,
			"parent_container", val, sizeof(val));
		return val[0] ? atoi(val) : -1;
	}
	void _changeParamHighRes(unsigned char group, unsigned char index,
		const unsigned char lsb, const unsigned char msb
	) {
		double change = lsb + (msb << 7);
		if (change > 8192) {
			change -= 16384;
		}
		change /= 8191.0;
		switch (group) {
			case PARAM_GROUP_VOLUME:
				if (MediaTrack* track = this->_getTrackFromNumInBank(index)) {
					CSurf_SetSurfaceVolume(track, CSurf_OnVolumeChange(track, change, true),
						nullptr);
				}
				break;
			case PARAM_GROUP_PAN:
				if (MediaTrack* track = this->_getTrackFromNumInBank(index)) {
					CSurf_SetSurfacePan(track, CSurf_OnPanChange(track, change, true),
						nullptr);
				}
				break;
			case PARAM_GROUP_PLUGIN:
				this->_changeFxParamValue(index, change);
				break;
		}
	}
	void _toggleCountIn() {
		int size = 0;
		const int index = projectconfig_var_getoffs("projmetroen", &size);
		int& metro = *(int*)projectconfig_var_addr(nullptr, index);
		if (metro & 16) {
			metro &= ~16;
			this->_sendCc(CMD_COUNT, 0);
		} else {
			Main_OnCommand(41745, 0);
			metro |= 16;
			this->_sendCc(CMD_COUNT, 1);
		}
	}
	bool _isUsingMixerForFx() {
		return this->_protocolVersion < 4 && !this->_isBankNavForTracks;
	}
	void _navigateFx(bool next) {
		const int topCount = TrackFX_GetCount(this->_lastSelectedTrack);
		const bool isTopFx = this->_selectedFx < topCount;
		const int parentFx = isTopFx ? -1 : this->_getParentFx(this->_selectedFx);
		if (!isTopFx && parentFx == -1) {
			return;
		}
		if (next) {
			const int childFx = this->_getChildFx(this->_selectedFx, 0);
			if (childFx != -1) {
				this->_selectedFx = childFx;
				this->_fxChanged();
				return;
			}
			if (isTopFx) {
				if (this->_selectedFx + 1 < topCount) {
					++this->_selectedFx;
					this->_fxChanged();
				}
				return;
			}
			int ancestorFx = parentFx;
			int fx = this->_selectedFx;
			for (; ;) {
				if (ancestorFx == -1) {
					if (fx + 1 < topCount) {
						this->_selectedFx = fx + 1;
						this->_fxChanged();
					}
					return;
				}
				const int pos = this->_getChildFxPos(ancestorFx, fx);
				const int siblingFx = this->_getChildFx(ancestorFx, pos + 1);
				if (siblingFx != -1) {
					this->_selectedFx = siblingFx;
					this->_fxChanged();
					return;
				}
				fx = ancestorFx;
				ancestorFx = this->_getParentFx(ancestorFx);
			}
			return;
		}
		int siblingFx = -1;
		if (isTopFx) {
			if (this->_selectedFx == 0) {
				return;
			}
			siblingFx = this->_selectedFx - 1;
		} else {
			const int pos = this->_getChildFxPos(parentFx, this->_selectedFx);
			if (pos != 0) {
				siblingFx = this->_getChildFx(parentFx, pos - 1);
			}
		}
		if (siblingFx != -1) {
			this->_selectedFx = siblingFx;
			for (; ;) {
				const int childCount = this->_getFxChildCount(this->_selectedFx);
				if (childCount == 0) {
					break;
				}
				const int childFx = this->_getChildFx(this->_selectedFx, childCount - 1);
				if (childFx == -1) {
					break;
				}
				this->_selectedFx = childFx;
			}
			this->_fxChanged();
			return;
		}
		this->_selectedFx = parentFx;
		this->_fxChanged();
	}
	int _getChildFxPos(int parentFx, int childFx) {
		const int child0 = this->_getChildFx(parentFx, 0);
		if (child0 == childFx) {
			return 0;
		}
		const int child1 = this->_getChildFx(parentFx, 1);
		const int multiplier = child1 - child0;
		return (childFx - child0) / multiplier;
	}
	int _getFxChildCount(int parentFx) {
		char val[12] = "";
		TrackFX_GetNamedConfigParm(this->_lastSelectedTrack, parentFx,
			"container_count", val, sizeof(val));
		return val[0] ? atoi(val) : 0;
	}
};
IReaperControlSurface* createNiMidiSurface(int inDev, int outDev) {
	return new NiMidiSurface(inDev, outDev);
}

