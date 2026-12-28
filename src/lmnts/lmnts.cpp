#include "chugin.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "block.h"

#include "elements/dsp/part.h"

CK_DLL_CTOR(lmnts_ctor);
CK_DLL_DTOR(lmnts_dtor);
CK_DLL_TICKF(lmnts_tick);

CK_DLL_MFUN(lmnts_setSpace);
CK_DLL_MFUN(lmnts_getSpace);
CK_DLL_MFUN(lmnts_setNote);
CK_DLL_MFUN(lmnts_getNote);
CK_DLL_MFUN(lmnts_setStrength);
CK_DLL_MFUN(lmnts_getStrength);
CK_DLL_MFUN(lmnts_setModulation);
CK_DLL_MFUN(lmnts_getModulation);
CK_DLL_MFUN(lmnts_setModel);
CK_DLL_MFUN(lmnts_getModel);
CK_DLL_MFUN(lmnts_setEasterEgg);
CK_DLL_MFUN(lmnts_getEasterEgg);
CK_DLL_MFUN(lmnts_setSeed);
CK_DLL_MFUN(lmnts_getSeed);
CK_DLL_MFUN(lmnts_setGate);
CK_DLL_MFUN(lmnts_getGate);
CK_DLL_MFUN(lmnts_strike);

t_CKINT lmnts_data_offset = 0;

const int kBlock = elements::kMaxBlockSize;
const int kStrikeBlocks = 0.1f * elements::kSampleRate / kBlock;

// Panel maximum in the firmware. Some lookup tables would be read out of bounds at 1.0.
const float kPanelMax = 0.9995f;

struct LmntsData {
	chugable::BlockProcessor<2, 2, kBlock> blocks;
	elements::Part part;
	elements::Patch patch;  // what the script asked for, the part's own patch glides towards it
	elements::PerformanceState state;
	elements::ResonatorModel model;
	bool easter_egg;
	t_CKINT seed;
	bool held;
	bool rest;  // one low block, so that the next high one is a new attack
	int pulse;  // blocks left to keep the gate high, whether it's held or not
	uint16_t reverb_buffer[32768];
};

LmntsData* lmnts_data(Chuck_Object* SELF, CK_DL_API API) {
	return (LmntsData*)OBJ_MEMBER_INT(SELF, lmnts_data_offset);
}

// NaN leaves the value as it was.
t_CKFLOAT setClamped(float* value, void* ARGS, float min, float max) {
	const t_CKFLOAT arg = GET_NEXT_FLOAT(ARGS);
	if (!std::isnan(arg)) {
		*value = std::min<t_CKFLOAT>(std::max<t_CKFLOAT>(arg, min), max);
	}
	return *value;
}

template <float elements::Patch::*FIELD>
void CK_DLL_CALL lmnts_setPanel(Chuck_Object* SELF, void* ARGS, Chuck_DL_Return* RETURN, Chuck_VM*,
                                Chuck_VM_Shred*, CK_DL_API API) {
	RETURN->v_float = setClamped(&(lmnts_data(SELF, API)->patch.*FIELD), ARGS, 0.0f, kPanelMax);
}

template <float elements::Patch::*FIELD>
void CK_DLL_CALL lmnts_getPanel(Chuck_Object* SELF, void*, Chuck_DL_Return* RETURN, Chuck_VM*,
                                Chuck_VM_Shred*, CK_DL_API API) {
	RETURN->v_float = lmnts_data(SELF, API)->patch.*FIELD;
}

void addProperty(Chuck_DL_Query* QUERY, f_mfun set, f_mfun get, const char* type, const char* name,
                 const char* doc) {
	QUERY->add_mfun(QUERY, set, type, name);
	QUERY->add_arg(QUERY, type, "value");
	QUERY->doc_func(QUERY, doc);
	QUERY->add_mfun(QUERY, get, type, name);
	QUERY->doc_func(QUERY, doc);
}

template <float elements::Patch::*FIELD>
void addPanel(Chuck_DL_Query* QUERY, const char* name, const char* doc) {
	addProperty(QUERY, lmnts_setPanel<FIELD>, lmnts_getPanel<FIELD>, "float", name, doc);
}

CK_DLL_QUERY(Lmnts) {
	using elements::Patch;

	QUERY->setname(QUERY, "Lmnts");

	QUERY->begin_class(QUERY, "Lmnts", "UGen");
	QUERY->doc_class(
	   QUERY,
	   "Port of Mutable Instruments Elements, a modal synthesis voice: bow, blow and strike "
	   "exciters into a resonator, then reverb. Stereo out. "
	   "Input 0 (left) is blow: it follows the envelope and is smeared by a diffuser. "
	   "Input 1 (right) is strike: it goes straight to the resonator, gate or not. Both clip at "
	   "-1 and 1. A mono source chucked to Lmnts reaches both inputs. To use only one: "
	   "source => lmnts.chan(0) for blow, source => lmnts.chan(1) for strike.");

	QUERY->add_ctor(QUERY, lmnts_ctor);
	QUERY->add_dtor(QUERY, lmnts_dtor);

	QUERY->add_ugen_funcf(QUERY, lmnts_tick, NULL, 2, 2);

	addPanel<&Patch::exciter_envelope_shape>(
	   QUERY, "envelope",
	   "Envelope of the bow and blow exciters, 0 to 1. Below 0.4 it decays by itself, from short "
	   "and loud to longer. From 0.4 to 0.6 the sustain rises. Above 0.6 it sustains fully, with "
	   "attack and release getting faster towards 1.");
	addPanel<&Patch::exciter_bow_level>(
	   QUERY, "bowLevel", "Bow amount, 0 to 1. easterEgg: detune of the second oscillator.");
	addPanel<&Patch::exciter_bow_timbre>(
	   QUERY, "bowTimbre",
	   "Bow friction, 0 (smooth) to 1 (rough and bright). easterEgg: FM feedback.");
	addPanel<&Patch::exciter_blow_level>(
	   QUERY, "blowLevel",
	   "Breath noise amount, 0 to 1. Above 0.67 a tube tuned to the note is mixed in. "
	   "easterEgg: level of the first oscillator.");
	addPanel<&Patch::exciter_blow_meta>(
	   QUERY, "blowMeta",
	   "Color of the air flow, 0 to 1: position in the noise recording. "
	   "easterEgg: FM ratio of the first oscillator.");
	addPanel<&Patch::exciter_blow_timbre>(
	   QUERY, "blowTimbre",
	   "Pitch of the air flow, 0 (low) to 1 (bright). "
	   "easterEgg: FM amount of the first oscillator.");
	addPanel<&Patch::exciter_strike_level>(
	   QUERY, "strikeLevel",
	   "Strike amount, 0 to 1. Above 0.8 the raw strike is also mixed into the output. "
	   "easterEgg: level of the second oscillator.");
	addPanel<&Patch::exciter_strike_meta>(
	   QUERY, "strikeMeta",
	   "Kind of strike, 0 to 1: recorded hits up to 0.4, mallet up to 0.6, plectrum up to 0.8, "
	   "then a stream of particles that lasts while the gate is high. "
	   "easterEgg: FM ratio of the second oscillator.");
	addPanel<&Patch::exciter_strike_timbre>(
	   QUERY, "strikeTimbre",
	   "Brightness and speed of the strike, 0 to 1. "
	   "easterEgg: FM amount of the second oscillator.");
	addPanel<&Patch::resonator_geometry>(
	   QUERY, "geometry",
	   "Structure of the resonator, 0 to 1. Model 0: spacing of the partials, from plate to "
	   "string to bell. Model 1: dispersion. Model 2: picks one of 11 chords. "
	   "easterEgg: filter type and resonance.");
	addPanel<&Patch::resonator_brightness>(
	   QUERY, "brightness",
	   "How well high partials ring, 0 (wood) to 1 (glass). easterEgg: filter cutoff.");
	addPanel<&Patch::resonator_damping>(
	   QUERY, "damping",
	   "Decay time, 0 (short) to 1 (long). Models 1 and 2 ring almost forever near 1. "
	   "easterEgg: envelope amount on the filter.");
	addPanel<&Patch::resonator_position>(
	   QUERY, "position",
	   "Where the resonator is excited, 0 to 1. Removes partials like a comb filter. "
	   "easterEgg: distance and speed of the rotation in space.");
	addProperty(
	   QUERY, lmnts_setSpace, lmnts_getSpace, "float", "space",
	   "Stereo width and reverb, 0 to 2. Up to 0.05 the left output is the raw exciter and the "
	   "right one is the resonator. From 0.1 to 0.8 the sound gets wider, from 0.6 to 1 reverb "
	   "comes in. Nothing changes from 1 to 1.75. Above 1.75 the reverb tail freezes and new sound "
	   "stays out of it: use 2 to freeze.");

	addProperty(QUERY, lmnts_setNote, lmnts_getNote, "float", "note",
	            "Pitch as a MIDI note number, 0 to 127, fractions allowed. Also bends a sound that "
	            "is still ringing.");
	addProperty(QUERY, lmnts_setModulation, lmnts_getModulation, "float", "modulation",
	            "Offset added to the note, -60 to 60 semitones, for FM and vibrato. Read 2000 times "
	            "per second.");
	addProperty(QUERY, lmnts_setStrength, lmnts_getStrength, "float", "strength",
	            "Accent, 0 to 1: -15 dB to +15 dB, 0.5 is neutral. easterEgg: above 0.5 it holds the "
	            "sound open without a gate.");

	addProperty(QUERY, lmnts_setModel, lmnts_getModel, "int", "model",
	            "Resonator: 0 modal, 1 string, 2 chord of five strings. The bow only gets its real "
	            "friction loop with 0, the strings receive it as noise.");
	addProperty(QUERY, lmnts_setEasterEgg, lmnts_getEasterEgg, "int", "easterEgg",
	            "1 replaces the whole voice with Ominous, a dark FM synth with two oscillators. Its "
	            "inputs modulate the first (left) and the second (right) oscillator. 0 goes back.");
	addProperty(QUERY, lmnts_setSeed, lmnts_getSeed, "int", "seed",
	            "Every module sounds a bit different, based on the serial number of its chip: noise "
	            "recordings, plectrum, stereo movement and reverb color. Each seed is another module. "
	            "Default 0.");

	addProperty(QUERY, lmnts_setGate, lmnts_getGate, "int", "gate",
	            "1 starts a note and holds it, 0 releases it. 1 has no effect if already held.");

	QUERY->add_mfun(QUERY, lmnts_strike, "void", "strike");
	QUERY->doc_func(QUERY,
	                "Start a note and release it after 100 ms. If the gate is held, start the note "
	                "again and keep holding.");

	lmnts_data_offset = QUERY->add_mvar(QUERY, "int", "@lmnts_data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

// Part::Seed writes a few fields of the part's patch that are not on the panel.
void applySeed(LmntsData* x) {
	uint32_t seed = static_cast<uint32_t>(x->seed);
	*x->part.mutable_patch() = x->patch;
	x->part.Seed(&seed, 1);
	x->patch = *x->part.mutable_patch();
}

// Part::Init leaves some fields alone, as firmware objects are zeroed globals.
void resetPart(LmntsData* x) {
	std::memset(static_cast<void*>(&x->part), 0, sizeof(x->part));
	x->part.Init(x->reverb_buffer);
}

void startNote(LmntsData* x, int blocks) {
	x->rest = x->part.gate();
	x->pulse = blocks;
}

bool nextGate(LmntsData* x) {
	if (x->rest) {
		x->rest = false;
		return false;
	}
	if (x->pulse > 0) {
		x->pulse--;
		return true;
	}
	return x->held;
}

float glide(float from, float to, float amount) { return from + (to - from) * amount; }

// Same smoothing as the firmware's CvScaler.
void updatePatch(LmntsData* x) {
	elements::Patch* current = x->part.mutable_patch();
	elements::Patch next = x->patch;

	next.exciter_blow_meta = glide(current->exciter_blow_meta, next.exciter_blow_meta, 0.05f);
	next.exciter_strike_meta = glide(current->exciter_strike_meta, next.exciter_strike_meta, 0.05f);
	next.resonator_geometry = glide(current->resonator_geometry, next.resonator_geometry, 0.05f);
	next.resonator_position = glide(current->resonator_position, next.resonator_position, 0.01f);
	next.space = glide(current->space, next.space, 0.01f);
	*current = next;
}

void renderBlock(LmntsData* x, const float* in, float* out) {
	float blow[kBlock];
	float strike[kBlock];
	float main[kBlock];
	float aux[kBlock];

	for (int i = 0; i < kBlock; i++) {
		blow[i] = in[i * 2];
		strike[i] = in[i * 2 + 1];
	}

	updatePatch(x);
	x->part.set_resonator_model(x->model);
	x->part.set_easter_egg(x->easter_egg);
	x->state.gate = nextGate(x);
	x->part.Process(x->state, blow, strike, main, aux, kBlock);

	// The part resets its resonator when it gets too loud, but that check misses NaN.
	if (!std::isfinite(main[kBlock - 1] + aux[kBlock - 1])) {
		resetPart(x);
		applySeed(x);
		std::fill(out, out + kBlock * 2, 0.0f);
		return;
	}

	// Same output stage as the firmware, where aux is the left channel.
	for (int i = 0; i < kBlock; i++) {
		out[i * 2] = stmlib::SoftClip(aux[i] * 0.5f);
		out[i * 2 + 1] = stmlib::SoftClip(main[i] * 0.5f);
	}
}

// NaN fails the comparison and becomes -1, so it never reaches the filters.
float clipInput(SAMPLE x) { return std::min<SAMPLE>(std::max<SAMPLE>(-1.0f, x), 1.0f); }

CK_DLL_CTOR(lmnts_ctor) {
	LmntsData* x = new LmntsData();
	OBJ_MEMBER_INT(SELF, lmnts_data_offset) = (t_CKINT)x;

	x->blocks.Init(API->vm->srate(VM), elements::kSampleRate);
	resetPart(x);
	x->patch = *x->part.mutable_patch();
	applySeed(x);

	x->state.note = 48.0f;
	x->state.strength = 0.5f;
}

CK_DLL_DTOR(lmnts_dtor) {
	delete lmnts_data(SELF, API);
	OBJ_MEMBER_INT(SELF, lmnts_data_offset) = 0;
}

CK_DLL_TICKF(lmnts_tick) {
	LmntsData* x = lmnts_data(SELF, API);
	const auto render = [x](const float* block_in, float* block_out) {
		renderBlock(x, block_in, block_out);
	};

	for (t_CKUINT i = 0; i < nframes; i++) {
		const float frame_in[2] = {clipInput(in[i * 2]), clipInput(in[i * 2 + 1])};
		float frame_out[2];
		x->blocks.Tick(frame_in, frame_out, render);
		out[i * 2] = frame_out[0];
		out[i * 2 + 1] = frame_out[1];
	}

	return TRUE;
}

CK_DLL_MFUN(lmnts_setSpace) {
	RETURN->v_float = setClamped(&lmnts_data(SELF, API)->patch.space, ARGS, 0.0f, 2.0f);
}

CK_DLL_MFUN(lmnts_getSpace) { RETURN->v_float = lmnts_data(SELF, API)->patch.space; }

CK_DLL_MFUN(lmnts_setNote) {
	RETURN->v_float = setClamped(&lmnts_data(SELF, API)->state.note, ARGS, 0.0f, 127.0f);
}

CK_DLL_MFUN(lmnts_getNote) { RETURN->v_float = lmnts_data(SELF, API)->state.note; }

CK_DLL_MFUN(lmnts_setStrength) {
	RETURN->v_float = setClamped(&lmnts_data(SELF, API)->state.strength, ARGS, 0.0f, 1.0f);
}

CK_DLL_MFUN(lmnts_getStrength) { RETURN->v_float = lmnts_data(SELF, API)->state.strength; }

CK_DLL_MFUN(lmnts_setModulation) {
	RETURN->v_float = setClamped(&lmnts_data(SELF, API)->state.modulation, ARGS, -60.0f, 60.0f);
}

CK_DLL_MFUN(lmnts_getModulation) { RETURN->v_float = lmnts_data(SELF, API)->state.modulation; }

CK_DLL_MFUN(lmnts_setModel) {
	const t_CKINT last = elements::RESONATOR_MODEL_STRINGS;
	const t_CKINT model = std::min(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), last);
	lmnts_data(SELF, API)->model = static_cast<elements::ResonatorModel>(model);
	RETURN->v_int = model;
}

CK_DLL_MFUN(lmnts_getModel) { RETURN->v_int = lmnts_data(SELF, API)->model; }

CK_DLL_MFUN(lmnts_setEasterEgg) {
	LmntsData* x = lmnts_data(SELF, API);
	x->easter_egg = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->easter_egg;
}

CK_DLL_MFUN(lmnts_getEasterEgg) { RETURN->v_int = lmnts_data(SELF, API)->easter_egg; }

CK_DLL_MFUN(lmnts_setSeed) {
	LmntsData* x = lmnts_data(SELF, API);
	x->seed = GET_NEXT_INT(ARGS);
	applySeed(x);
	RETURN->v_int = x->seed;
}

CK_DLL_MFUN(lmnts_getSeed) { RETURN->v_int = lmnts_data(SELF, API)->seed; }

CK_DLL_MFUN(lmnts_setGate) {
	LmntsData* x = lmnts_data(SELF, API);
	const bool on = GET_NEXT_INT(ARGS) != 0;

	// One guaranteed block, so that a gate shorter than a block still plays.
	if (on && !x->held) {
		startNote(x, 1);
	}
	x->held = on;
	RETURN->v_int = on;
}

CK_DLL_MFUN(lmnts_getGate) { RETURN->v_int = lmnts_data(SELF, API)->held; }

CK_DLL_MFUN(lmnts_strike) { startNote(lmnts_data(SELF, API), kStrikeBlocks); }
