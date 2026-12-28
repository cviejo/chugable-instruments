#include "chugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "block.h"
#include "plaits/dsp/voice.h"

struct EngineInfo {
	const char* name;
	bool own_envelope;  // never goes through the low-pass gate, reacts to accent
	const char* doc;    // harmonics, timbre, morph
};

// The firmware's own order. On the panel, 8-15 are the first bank (pitched), 16-23 the second
// (noise and percussion), and 0-7 the third one, added in firmware 1.2.
static const EngineInfo kEngines[plaits::kMaxEngines] = {
   {"vcf", false, "classic waveforms and filter: resonance, cutoff, waveform and sub"},
   {"phase", false, "phase distortion: modulator ratio, amount, asymmetry"},
   {"dx1", true, "six-op FM, bank 1: one of 32 patches, brightness, envelope time"},
   {"dx2", true, "six-op FM, bank 2: one of 32 patches, brightness, envelope time"},
   {"dx3", true, "six-op FM, bank 3: one of 32 patches, brightness, envelope time"},
   {"terrain", false, "wave terrain: terrain, path size, path offset"},
   {"stringmachine", false, "string machine: chord, filter and chorus, registration"},
   {"chip", false, "chiptune: chord, arpeggio (inversion in a drone), pulse shape"},
   {"va", false, "virtual analog pair: detuning, square shape, saw shape"},
   {"shaper", false, "waveshaper: shaper curve, fold amount, asymmetry"},
   {"fm", false, "two-op FM: ratio, amount, feedback"},
   {"grain", false, "formants: second formant ratio, formant frequency, width and shape"},
   {"additive", false, "harmonics: number of bumps, main harmonic, bump width"},
   {"wavetable", false, "wavetable: bank, row, column"},
   {"chord", false, "chords: chord, inversion, waveform"},
   {"speech", false, "speech: vowels to words, voice character, phoneme or word"},
   {"swarm", false, "swarm of grains: pitch spread, density, grain length"},
   {"noise", false, "clocked noise: filter type, clock rate, resonance"},
   {"particle", false, "dust: frequency spread, density, reverb to resonance"},
   {"string", true, "plucked string: inharmonicity, brightness, decay"},
   {"modal", true, "struck resonator: material, brightness, decay"},
   {"kick", true, "bass drum: punch and drive, brightness, decay"},
   {"snare", true, "snare drum: snares amount, shell modes, decay"},
   {"hat", true, "hi-hat: metal to noise, brightness, decay"},
};

static const int kDefaultEngine = 8;

// 3 ms, the length used by the firmware's own test. Also how long a six-op FM key is held.
static const int kPulseBlocks = 12;

// Same as on the module. The largest user, the particle engine, needs all of it.
static const size_t kSharedBufferSize = 16384;

struct PltsData {
	plaits::Voice voice;
	plaits::Patch patch;
	plaits::Modulations modulations;
	chugable::BlockSource<2, plaits::kBlockSize> source;

	bool drone;
	bool follow;
	bool gate;
	bool strike;  // a note is waiting to start
	int pulse;    // blocks left in the trigger pulse
	float level;
	float gain;

	alignas(16) char shared_buffer[kSharedBufferSize];
};

t_CKINT plts_data_offset = 0;

static PltsData* GetData(Chuck_Object* SELF, CK_DL_API API) {
	return (PltsData*)OBJ_MEMBER_INT(SELF, plts_data_offset);
}

// NaN leaves the field as it was.
static t_CKFLOAT Store(float* field, t_CKFLOAT value, t_CKFLOAT low, t_CKFLOAT high) {
	if (!std::isnan(value)) {
		*field = std::max(low, std::min(high, value));
	}
	return *field;
}

// A new note needs a low block first if the trigger is still high from the previous one.
static float NextTrigger(PltsData* x) {
	if (x->strike) {
		if (x->modulations.trigger > 0.0f) {
			return 0.0f;
		}
		x->strike = false;
		x->pulse = kPulseBlocks;
	}
	if (x->pulse > 0) {
		x->pulse--;
		return 1.0f;
	}
	return x->gate ? 1.0f : 0.0f;
}

static void RenderBlock(PltsData* x, float* out) {
	// With level patched, the low-pass gate follows level and ignores triggers. Without it, level is
	// not used at all. So level goes to the voice where the gate is out of the way or has to follow,
	// and scales the output everywhere else.
	const bool patched = x->follow || kEngines[x->patch.engine].own_envelope;

	x->modulations.trigger = NextTrigger(x);
	x->modulations.trigger_patched = !x->drone;
	x->modulations.level_patched = patched;
	// Inverse of the compression in Voice::Render, which makes level the exact accent.
	x->modulations.level = 0.3f * x->level / (1.3f - x->level);

	plaits::Voice::Frame frames[plaits::kBlockSize];
	x->voice.Render(x->patch, x->modulations, frames, plaits::kBlockSize);

	const float step = ((patched ? 1.0f : x->level) - x->gain) / plaits::kBlockSize;

	for (size_t i = 0; i < plaits::kBlockSize; i++) {
		x->gain += step;
		// The voice renders upside down, for the inverting output stage of the module.
		out[i * 2] = frames[i].out * x->gain / -32768.0f;
		out[i * 2 + 1] = frames[i].aux * x->gain / -32768.0f;
	}
}

CK_DLL_CTOR(plts_ctor);
CK_DLL_DTOR(plts_dtor);
CK_DLL_TICKF(plts_tick);

CK_DLL_MFUN(plts_setEngine);
CK_DLL_MFUN(plts_setEngineName);
CK_DLL_MFUN(plts_getEngine);
CK_DLL_MFUN(plts_setNote);
CK_DLL_MFUN(plts_getNote);
CK_DLL_MFUN(plts_setHarmonics);
CK_DLL_MFUN(plts_getHarmonics);
CK_DLL_MFUN(plts_setTimbre);
CK_DLL_MFUN(plts_getTimbre);
CK_DLL_MFUN(plts_setMorph);
CK_DLL_MFUN(plts_getMorph);
CK_DLL_MFUN(plts_setDecay);
CK_DLL_MFUN(plts_getDecay);
CK_DLL_MFUN(plts_setColour);
CK_DLL_MFUN(plts_getColour);
CK_DLL_MFUN(plts_setLevel);
CK_DLL_MFUN(plts_getLevel);
CK_DLL_MFUN(plts_setFM);
CK_DLL_MFUN(plts_getFM);
CK_DLL_MFUN(plts_setTimbreMod);
CK_DLL_MFUN(plts_getTimbreMod);
CK_DLL_MFUN(plts_setMorphMod);
CK_DLL_MFUN(plts_getMorphMod);
CK_DLL_MFUN(plts_setDrone);
CK_DLL_MFUN(plts_getDrone);
CK_DLL_MFUN(plts_setFollow);
CK_DLL_MFUN(plts_getFollow);
CK_DLL_MFUN(plts_setGate);
CK_DLL_MFUN(plts_getGate);
CK_DLL_MFUN(plts_trigger);

static void AddParameter(Chuck_DL_Query* QUERY, const char* type, const char* name, f_mfun set,
                         f_mfun get, const char* doc) {
	QUERY->add_mfun(QUERY, set, type, name);
	QUERY->add_arg(QUERY, type, "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, get, type, name);
	QUERY->doc_func(QUERY, doc);
}

static std::string ClassDoc() {
	std::string doc =
	   "Mutable Instruments Plaits: 24 synthesis engines with the same few controls. Main output on "
	   "the left, a variation of it on the right. Silent until trigger(), gate(1) or drone(1). "
	   "Engines, with what harmonics, timbre and morph do in each:";

	for (int i = 0; i < plaits::kMaxEngines; i++) {
		doc += "\n" + std::to_string(i) + " " + kEngines[i].name + " - " + kEngines[i].doc;
	}
	return doc;
}

CK_DLL_QUERY(Plts) {
	static const std::string doc = ClassDoc();

	QUERY->setname(QUERY, "Plts");

	QUERY->begin_class(QUERY, "Plts", "UGen");
	QUERY->doc_class(QUERY, doc.c_str());

	QUERY->add_ctor(QUERY, plts_ctor);
	QUERY->add_dtor(QUERY, plts_dtor);

	QUERY->add_ugen_funcf(QUERY, plts_tick, NULL, 0, 2);

	AddParameter(QUERY, "int", "engine", plts_setEngine, plts_getEngine,
	             "Engine number, 0 to 23, see the list in the class description. Default 8, va.");
	QUERY->add_mfun(QUERY, plts_setEngineName, "int", "engine");
	QUERY->add_arg(QUERY, "string", "name");
	QUERY->doc_func(QUERY,
	                "Engine by name: vcf, phase, dx1, dx2, dx3, terrain, stringmachine, chip, va, "
	                "shaper, fm, grain, additive, wavetable, chord, speech, swarm, noise, particle, "
	                "string, modal, kick, snare, hat. Returns its number. An unknown name changes "
	                "nothing.");

	AddParameter(QUERY, "float", "note", plts_setNote, plts_getNote,
	             "Pitch as a MIDI note, with fractions, -119 to 120.");
	AddParameter(QUERY, "float", "harmonics", plts_setHarmonics, plts_getHarmonics,
	             "0 to 1, depends on the engine.");
	AddParameter(QUERY, "float", "timbre", plts_setTimbre, plts_getTimbre,
	             "0 to 1, depends on the engine. Mostly dark to bright.");
	AddParameter(QUERY, "float", "morph", plts_setMorph, plts_getMorph,
	             "0 to 1, depends on the engine. The decay time for string, modal and drums.");
	AddParameter(QUERY, "float", "decay", plts_setDecay, plts_getDecay,
	             "Decay time of the internal envelope and the low-pass gate, 0 to 1.");
	AddParameter(QUERY, "float", "colour", plts_setColour, plts_getColour,
	             "Low-pass gate response, from 0 (filter closes with the volume) to 1 (volume only).");
	AddParameter(QUERY, "float", "level", plts_setLevel, plts_getLevel,
	             "Velocity, 0 to 1. Accent for dx1-3, string, modal and drums, volume for the rest.");
	AddParameter(QUERY, "float", "fm", plts_setFM, plts_getFM,
	             "Envelope to pitch, -1 to 1. Sets the intonation of the words in speech.");
	AddParameter(QUERY, "float", "timbreMod", plts_setTimbreMod, plts_getTimbreMod,
	             "Envelope to timbre, -1 to 1. Sets the envelope shape in chip.");
	AddParameter(QUERY, "float", "morphMod", plts_setMorphMod, plts_getMorphMod,
	             "Envelope to morph, -1 to 1. Sets the speed of the words in speech.");

	AddParameter(QUERY, "int", "drone", plts_setDrone, plts_getDrone,
	             "1: sound continuously and ignore trigger and gate. 0: wait for notes (default).");
	AddParameter(QUERY, "int", "follow", plts_setFollow, plts_getFollow,
	             "1: level opens and closes the low-pass gate directly, for your own envelopes, with or "
	             "without drone. 0: triggers strike the gate (default). No effect on engines that "
	             "never use the gate: dx1-3, string, modal and drums.");
	AddParameter(QUERY, "int", "gate", plts_setGate, plts_getGate,
	             "1 starts a note and holds the key, 0 releases it. Only dx1-3 sustain while held.");

	QUERY->add_mfun(QUERY, plts_trigger, "void", "trigger");
	QUERY->doc_func(QUERY, "Play a note with a 3 ms pulse.");

	plts_data_offset = QUERY->add_mvar(QUERY, "int", "@plts_data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

CK_DLL_CTOR(plts_ctor) {
	// The firmware counts on zeroed globals, hence the ().
	PltsData* x = new PltsData();
	OBJ_MEMBER_INT(SELF, plts_data_offset) = (t_CKINT)x;

	stmlib::BufferAllocator allocator(x->shared_buffer, kSharedBufferSize);
	x->voice.Init(&allocator);
	x->source.Init(API->vm->srate(VM), plaits::kCorrectedSampleRate);

	x->patch.engine = kDefaultEngine;
	x->patch.note = 48.0f;
	x->patch.harmonics = 0.5f;
	x->patch.timbre = 0.5f;
	x->patch.morph = 0.5f;
	x->patch.decay = 0.5f;
	x->patch.lpg_colour = 0.5f;
	x->level = 0.8f;  // the accent used by the module when nothing is plugged into level
}

CK_DLL_DTOR(plts_dtor) {
	delete GetData(SELF, API);
	OBJ_MEMBER_INT(SELF, plts_data_offset) = 0;
}

CK_DLL_TICKF(plts_tick) {
	PltsData* x = GetData(SELF, API);

	for (t_CKUINT i = 0; i < nframes; i++) {
		x->source.Tick(out + i * 2, [x](float* block) { RenderBlock(x, block); });
	}
	return TRUE;
}

CK_DLL_MFUN(plts_setEngine) {
	PltsData* x = GetData(SELF, API);
	const t_CKINT last = plaits::kMaxEngines - 1;
	x->patch.engine = std::max<t_CKINT>(0, std::min(last, GET_NEXT_INT(ARGS)));
	RETURN->v_int = x->patch.engine;
}

CK_DLL_MFUN(plts_setEngineName) {
	PltsData* x = GetData(SELF, API);
	const std::string name = GET_NEXT_STRING_SAFE(ARGS);
	int engine = 0;

	while (engine < plaits::kMaxEngines && name != kEngines[engine].name) {
		engine++;
	}
	if (engine < plaits::kMaxEngines) {
		x->patch.engine = engine;
	} else {
		fprintf(stderr, "[Plts]: unknown engine '%s', keeping '%s'\n", name.c_str(),
		        kEngines[x->patch.engine].name);
	}
	RETURN->v_int = x->patch.engine;
}

CK_DLL_MFUN(plts_getEngine) { RETURN->v_int = GetData(SELF, API)->patch.engine; }

CK_DLL_MFUN(plts_setNote) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.note, GET_NEXT_FLOAT(ARGS), -119.0, 120.0);
}

CK_DLL_MFUN(plts_getNote) { RETURN->v_float = GetData(SELF, API)->patch.note; }

CK_DLL_MFUN(plts_setHarmonics) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.harmonics, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getHarmonics) { RETURN->v_float = GetData(SELF, API)->patch.harmonics; }

CK_DLL_MFUN(plts_setTimbre) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.timbre, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getTimbre) { RETURN->v_float = GetData(SELF, API)->patch.timbre; }

CK_DLL_MFUN(plts_setMorph) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.morph, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getMorph) { RETURN->v_float = GetData(SELF, API)->patch.morph; }

CK_DLL_MFUN(plts_setDecay) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.decay, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getDecay) { RETURN->v_float = GetData(SELF, API)->patch.decay; }

CK_DLL_MFUN(plts_setColour) {
	RETURN->v_float = Store(&GetData(SELF, API)->patch.lpg_colour, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getColour) { RETURN->v_float = GetData(SELF, API)->patch.lpg_colour; }

CK_DLL_MFUN(plts_setLevel) {
	RETURN->v_float = Store(&GetData(SELF, API)->level, GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(plts_getLevel) { RETURN->v_float = GetData(SELF, API)->level; }

CK_DLL_MFUN(plts_setFM) {
	float* amount = &GetData(SELF, API)->patch.frequency_modulation_amount;
	RETURN->v_float = Store(amount, GET_NEXT_FLOAT(ARGS), -1.0, 1.0);
}

CK_DLL_MFUN(plts_getFM) { RETURN->v_float = GetData(SELF, API)->patch.frequency_modulation_amount; }

CK_DLL_MFUN(plts_setTimbreMod) {
	float* amount = &GetData(SELF, API)->patch.timbre_modulation_amount;
	RETURN->v_float = Store(amount, GET_NEXT_FLOAT(ARGS), -1.0, 1.0);
}

CK_DLL_MFUN(plts_getTimbreMod) { RETURN->v_float = GetData(SELF, API)->patch.timbre_modulation_amount; }

CK_DLL_MFUN(plts_setMorphMod) {
	float* amount = &GetData(SELF, API)->patch.morph_modulation_amount;
	RETURN->v_float = Store(amount, GET_NEXT_FLOAT(ARGS), -1.0, 1.0);
}

CK_DLL_MFUN(plts_getMorphMod) { RETURN->v_float = GetData(SELF, API)->patch.morph_modulation_amount; }

CK_DLL_MFUN(plts_setDrone) {
	PltsData* x = GetData(SELF, API);
	x->drone = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->drone;
}

CK_DLL_MFUN(plts_getDrone) { RETURN->v_int = GetData(SELF, API)->drone; }

CK_DLL_MFUN(plts_setFollow) {
	PltsData* x = GetData(SELF, API);
	x->follow = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->follow;
}

CK_DLL_MFUN(plts_getFollow) { RETURN->v_int = GetData(SELF, API)->follow; }

CK_DLL_MFUN(plts_setGate) {
	PltsData* x = GetData(SELF, API);
	const bool gate = GET_NEXT_INT(ARGS) != 0;
	x->strike = x->strike || (gate && !x->gate);
	x->gate = gate;
	RETURN->v_int = gate;
}

CK_DLL_MFUN(plts_getGate) { RETURN->v_int = GetData(SELF, API)->gate; }

CK_DLL_MFUN(plts_trigger) { GetData(SELF, API)->strike = true; }
