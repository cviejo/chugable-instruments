#include "chugin.h"

#include <algorithm>
#include <cmath>

#include "block.h"

#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
#include "rings/dsp/strummer.h"

CK_DLL_CTOR(rings_ctor);
CK_DLL_DTOR(rings_dtor);

CK_DLL_MFUN(rings_setBlocks);
CK_DLL_MFUN(rings_getBlocks);
CK_DLL_MFUN(rings_setBrightness);
CK_DLL_MFUN(rings_getBrightness);
CK_DLL_MFUN(rings_setDamping);
CK_DLL_MFUN(rings_getDamping);
CK_DLL_MFUN(rings_setEasterEgg);
CK_DLL_MFUN(rings_getEasterEgg);
CK_DLL_MFUN(rings_setFM);
CK_DLL_MFUN(rings_getFM);
CK_DLL_MFUN(rings_setInternalExciter);
CK_DLL_MFUN(rings_getInternalExciter);
CK_DLL_MFUN(rings_setAutoStrum);
CK_DLL_MFUN(rings_getAutoStrum);
CK_DLL_MFUN(rings_setModel);
CK_DLL_MFUN(rings_getModel);
CK_DLL_MFUN(rings_setNote);
CK_DLL_MFUN(rings_getNote);
CK_DLL_MFUN(rings_setPartials);
CK_DLL_MFUN(rings_getPartials);
CK_DLL_MFUN(rings_setPolyphony);
CK_DLL_MFUN(rings_getPolyphony);
CK_DLL_MFUN(rings_setPosition);
CK_DLL_MFUN(rings_getPosition);
CK_DLL_MFUN(rings_setChord);
CK_DLL_MFUN(rings_getChord);
CK_DLL_MFUN(rings_getStructure);
CK_DLL_MFUN(rings_setStructure);
CK_DLL_MFUN(rings_getTonic);
CK_DLL_MFUN(rings_setTonic);

CK_DLL_MFUN(rings_strum);
CK_DLL_TICKF(rings_tick);

t_CKINT rings_data_offset = 0;

const int kBlock = rings::kMaxBlockSize;
const float kStructureMax = 0.9995f;
// Largest float below 1: keeps Interpolate(lut_4_decades, damping, 256) in bounds.
const float kDampingMax = 0.99999994f;
// Keep note + tonic + fm inside the pitch tables (with room for the string models' -12..+24
// semitone offsets and the -69 semitone offset here), based on the notes actually held.
const float kPitchMin = -47.0f;
const float kPitchMax = 172.0f;

struct RingsData {
	chugable::BlockProcessor<1, 2, kBlock> processor;
	rings::Part part;
	rings::Patch patch;
	rings::PerformanceState state;
	rings::StringSynthPart string_synth;
	rings::Strummer strummer;
	uint16_t* reverb_buffer;
	bool easter_egg;
	bool internal_exciter;
	bool sync_strummer;
	t_CKINT block_mode;
	t_CKINT model;
	t_CKINT auto_strum;
	t_CKINT pending_strums;
	float note_min;
	float note_max;
};

static RingsData* GetData(Chuck_Object* SELF, CK_DL_API API) {
	return (RingsData*)OBJ_MEMBER_INT(SELF, rings_data_offset);
}

// NaN keeps the current value.
static t_CKFLOAT SetClamped(float* field, void* ARGS, t_CKFLOAT min, t_CKFLOAT max) {
	const t_CKFLOAT value = GET_NEXT_FLOAT(ARGS);
	if (!std::isnan(value)) {
		*field = std::min(std::max(value, min), max);
	}
	return *field;
}

static t_CKFLOAT SetTonicFm(RingsData* x, float* field, void* ARGS, t_CKFLOAT min,
                            t_CKFLOAT max) {
	const t_CKFLOAT value = GET_NEXT_FLOAT(ARGS);
	if (std::isnan(value)) {
		return *field;
	}

	*field = std::min(std::max(value, min), max);
	const t_CKFLOAT sum = x->state.tonic + x->state.fm;
	const t_CKFLOAT low = kPitchMin - x->note_min;
	const t_CKFLOAT high = kPitchMax - x->note_max;
	if (sum < low) {
		*field += low - sum;
	}
	if (sum > high) {
		*field -= sum - high;
	}
	return *field;
}

static void ApplyModel(RingsData* x) {
	x->part.set_model(static_cast<rings::ResonatorModel>(x->model));
	x->string_synth.set_fx(static_cast<rings::FxType>(x->model));
}

static void ResetRate(RingsData* x, t_CKUINT srate) {
	if (x->block_mode) {
		x->processor.Init(srate, rings::kSampleRate);
		x->strummer.Init(0.01f, rings::kSampleRate / rings::kMaxBlockSize);
	} else {
		x->strummer.Init(0.01f, srate / 128);
	}
	x->state.strum = false;
	x->pending_strums = 0;
	x->sync_strummer = true;
}

static void BeforeStrum(RingsData* x) {
	x->state.internal_strum = x->auto_strum != 0;
	x->state.internal_note = x->auto_strum != 1;
	x->state.internal_exciter = x->auto_strum == 2 ? false : x->internal_exciter;
}

static void ProcessStrum(RingsData* x, const float* input, size_t size) {
	if (x->sync_strummer) {
		x->state.internal_strum = false;
		x->state.internal_note = false;
		x->state.strum = false;
		x->strummer.Process(NULL, 0, &x->state);
		x->sync_strummer = false;
	}

	const bool manual = x->pending_strums > 0;
	if (manual) {
		x->pending_strums--;
	}
	BeforeStrum(x);
	x->state.strum = manual;
	x->strummer.Process(input, size, &x->state);
	// Strummer only uses internal_exciter to choose its trigger source; restore the user setting
	// before the voice sees it. A manual strum ignores the inhibit timer.
	x->state.internal_exciter = x->internal_exciter;
	if (manual) {
		x->state.strum = true;
	}
}

static void RenderBlock(RingsData* x, const float* in, float* out) {
	const float* onset_input = (x->easter_egg && x->auto_strum != 2) ? NULL : in;
	ProcessStrum(x, onset_input, kBlock);

	float left[kBlock];
	float right[kBlock];
	if (x->easter_egg) {
		x->string_synth.Process(x->state, x->patch, in, left, right, kBlock);
	} else {
		x->part.Process(x->state, x->patch, in, left, right, kBlock);
	}
	for (int i = 0; i < kBlock; i++) {
		out[i * 2] = left[i];
		out[i * 2 + 1] = right[i];
	}
}

static void AddProperty(Chuck_DL_Query* QUERY, f_mfun set, f_mfun get, const char* type,
                        const char* name, const char* doc) {
	QUERY->add_mfun(QUERY, set, type, name);
	QUERY->add_arg(QUERY, type, "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, get, type, name);
	QUERY->doc_func(QUERY, doc);
}

CK_DLL_QUERY(Rings) {
	QUERY->setname(QUERY, "Rngs");

	QUERY->begin_class(QUERY, "Rngs", "UGen");
	QUERY->doc_class(
	   QUERY,
	   "Port of Mutable Instruments Rings, a modal/string/FM resonator with reverb. Stereo out; "
	   "the two inputs are averaged to mono. Pitch is note + tonic + fm semitones: note is a MIDI "
	   "note (default 48), tonic a transposition (default 0) and fm a pitch offset (default 0), so "
	   "note 57 with the defaults is A3. With blocks 1 (default) the DSP runs in its native "
	   "24-frame blocks at 48 kHz, resampled to the host rate; blocks 0 runs frame by frame at the "
	   "host rate like the old port. Set blocks once at the start; switching resets the buffers. "
	   "Models: 0 modal, 1 sympathetic strings, 2 string, 3 FM voice, 4 sympathetic strings "
	   "quantized (uses chord), 5 string and reverb. "
	   "Easter egg (easterEgg 1) replaces the resonator with a string synth; model selects the "
	   "effect: 0 formant, 1 chorus, 2 reverb, 3 formant 2, 4 ensemble, 5 reverb 2, and chord "
	   "selects the chord.");

	QUERY->add_ctor(QUERY, rings_ctor);
	QUERY->add_dtor(QUERY, rings_dtor);

	QUERY->add_ugen_funcf(QUERY, rings_tick, NULL, 2, 2);

	AddProperty(
	   QUERY, rings_setBlocks, rings_getBlocks, "int", "blocks",
	   "0: process one frame at a time at the host rate, no resampling (old behaviour). "
	   "1: process 24-frame blocks at 48 kHz, resampled to the host rate (default). Switching "
	   "resets the buffers and strummer state; best set once at the start.");

	AddProperty(QUERY, rings_setPolyphony, rings_getPolyphony, "int", "polyphony",
	            "Voices, 1 to 4, for both the resonator and the string synth. Default 1.");

	AddProperty(QUERY, rings_setPartials, rings_getPartials, "int", "partials",
	            "Maximum partials of the modal model, 2 to 60, rounded down to even. Default 60.");

	AddProperty(
	   QUERY, rings_setModel, rings_getModel, "int", "model",
	   "0 to 5: 0 modal, 1 sympathetic strings, 2 string, 3 FM voice, 4 sympathetic strings "
	   "quantized, 5 string and reverb. In easter egg mode the same number selects the string "
	   "synth effect: 0 formant, 1 chorus, 2 reverb, 3 formant 2, 4 ensemble, 5 reverb 2.");

	AddProperty(QUERY, rings_setNote, rings_getNote, "float", "note",
	            "MIDI note, 0 to 127, fractions allowed. Default 48. Pitch is note + tonic + fm.");
	AddProperty(QUERY, rings_setTonic, rings_getTonic, "float", "tonic",
	            "Transpose in semitones, -48 to 103. Default 0. Pitch is note + tonic + fm.");
	AddProperty(QUERY, rings_setFM, rings_getFM, "float", "fm",
	            "Pitch offset in semitones, -48 to 48. Default 0. Pitch is note + tonic + fm.");

	AddProperty(QUERY, rings_setStructure, rings_getStructure, "float", "structure",
	            "Model structure, 0 to 0.9995: partial spacing in modal, string spread in "
	            "sympathetic, dispersion in string, ratio in FM. On its own: does not change "
	            "chord.");
	AddProperty(QUERY, rings_setBrightness, rings_getBrightness, "float", "brightness",
	            "Brightness, 0 to 1.");
	AddProperty(QUERY, rings_setDamping, rings_getDamping, "float", "damping",
	            "Damping and decay time, 0 to 1.");
	AddProperty(QUERY, rings_setPosition, rings_getPosition, "float", "position",
	            "Position, 0 to 1: excitation point, FM feedback, or reverb mix.");

	AddProperty(QUERY, rings_setChord, rings_getChord, "int", "chord",
	            "Chord, 0 to 10, for the quantized sympathetic string model and the string synth "
	            "easter egg. Default 0.");

	AddProperty(QUERY, rings_setEasterEgg, rings_getEasterEgg, "int", "easterEgg",
	            "1 replaces the resonator with the string synth, using model as the effect. 0: "
	            "normal resonator (default).");
	AddProperty(QUERY, rings_setInternalExciter, rings_getInternalExciter, "int",
	            "internalExciter",
	            "1: excite the resonator with the internal exciter (default). 0: excite it only "
	            "from the input.");
	AddProperty(QUERY, rings_setAutoStrum, rings_getAutoStrum, "int", "autoStrum",
	            "0 off (default), 1 strum on note changes, 2 strum on input onsets. strum() still "
	            "works.");

	QUERY->add_mfun(QUERY, rings_strum, "void", "strum");
	QUERY->doc_func(QUERY, "Trigger one strum. Each call triggers one, even close after another.");

	rings_data_offset = QUERY->add_mvar(QUERY, "int", "@rings_data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

CK_DLL_CTOR(rings_ctor) {
	// The firmware counts on zeroed globals, hence the ().
	RingsData* x = new RingsData();
	OBJ_MEMBER_INT(SELF, rings_data_offset) = (t_CKINT)x;

	x->reverb_buffer = new uint16_t[32768]();
	x->part.Init(x->reverb_buffer);
	x->string_synth.Init(x->reverb_buffer);

	x->block_mode = 1;
	x->easter_egg = false;
	x->internal_exciter = true;
	x->model = 0;
	x->auto_strum = 0;
	x->note_min = 0.0f;
	x->note_max = 69.0f;

	x->patch.structure = 0.5f;
	x->patch.brightness = 0.5f;
	x->patch.damping = 0.5f;
	x->patch.position = 0.5f;

	x->state.note = 48.0f;
	x->state.tonic = 0.0f;
	x->state.fm = 0.0f;
	x->state.internal_exciter = true;
	x->state.internal_strum = false;
	x->state.internal_note = false;
	x->state.strum = false;
	x->state.chord = 0;

	x->part.set_polyphony(1);
	x->string_synth.set_polyphony(1);
	ApplyModel(x);

	ResetRate(x, API->vm->srate(VM));
}

CK_DLL_DTOR(rings_dtor) {
	RingsData* x = GetData(SELF, API);
	delete[] x->reverb_buffer;
	delete x;
	OBJ_MEMBER_INT(SELF, rings_data_offset) = 0;
}

CK_DLL_TICKF(rings_tick) {
	RingsData* x = GetData(SELF, API);

	if (x->block_mode) {
		const auto render = [x](const float* block_in, float* block_out) {
			RenderBlock(x, block_in, block_out);
		};
		for (t_CKUINT i = 0; i < nframes; i++) {
			float frame_in = (in[i * 2] + in[i * 2 + 1]) * 0.5f;
			float frame_out[2];
			x->processor.Tick(&frame_in, frame_out, render);
			out[i * 2] = frame_out[0];
			out[i * 2 + 1] = frame_out[1];
		}
		return TRUE;
	}

	for (t_CKUINT i = 0; i < nframes; i++) {
		const float input = (in[i * 2] + in[i * 2 + 1]) * 0.5f;
		const float* onset_input = (x->easter_egg && x->auto_strum != 2) ? NULL : &input;
		ProcessStrum(x, onset_input, 1);

		float left = 0.0f;
		float right = 0.0f;
		if (x->easter_egg) {
			x->string_synth.Process(x->state, x->patch, &input, &left, &right, 1);
		} else {
			x->part.Process(x->state, x->patch, &input, &left, &right, 1);
		}
		out[i * 2] = left;
		out[i * 2 + 1] = right;
	}

	return TRUE;
}

CK_DLL_MFUN(rings_setBlocks) {
	RingsData* x = GetData(SELF, API);
	const t_CKINT mode = std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), 1);
	if (mode != x->block_mode) {
		x->block_mode = mode;
		ResetRate(x, API->vm->srate(VM));
	}
	RETURN->v_int = x->block_mode;
}

CK_DLL_MFUN(rings_getBlocks) { RETURN->v_int = GetData(SELF, API)->block_mode; }

CK_DLL_MFUN(rings_setPolyphony) {
	RingsData* x = GetData(SELF, API);
	const t_CKINT polyphony =
	   std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 1), rings::kMaxPolyphony);
	x->part.set_polyphony(polyphony);
	x->string_synth.set_polyphony(polyphony);
	RETURN->v_int = x->part.polyphony();
}

CK_DLL_MFUN(rings_getPolyphony) { RETURN->v_int = GetData(SELF, API)->part.polyphony(); }

CK_DLL_MFUN(rings_setPartials) {
	RingsData* x = GetData(SELF, API);
	x->part.set_max_partials(GET_NEXT_INT(ARGS));
	RETURN->v_int = x->part.max_partials();
}

CK_DLL_MFUN(rings_getPartials) { RETURN->v_int = GetData(SELF, API)->part.max_partials(); }

CK_DLL_MFUN(rings_setModel) {
	RingsData* x = GetData(SELF, API);
	const t_CKINT last =
	   std::min<t_CKINT>(rings::RESONATOR_MODEL_LAST, rings::FX_LAST) - 1;
	x->model = std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), last);
	ApplyModel(x);
	RETURN->v_int = x->model;
}

CK_DLL_MFUN(rings_getModel) { RETURN->v_int = GetData(SELF, API)->model; }

CK_DLL_MFUN(rings_setNote) {
	RingsData* x = GetData(SELF, API);
	const t_CKFLOAT value = GET_NEXT_FLOAT(ARGS);
	if (!std::isnan(value)) {
		const float shift = x->state.tonic + x->state.fm;
		float note = std::min(std::max(static_cast<float>(value), 0.0f), 127.0f);
		note = std::min(std::max(note, kPitchMin - shift), kPitchMax - shift);
		x->state.note = note;
		x->note_min = std::min(x->note_min, note);
		x->note_max = std::max(x->note_max, note);
	}
	RETURN->v_float = x->state.note;
}

CK_DLL_MFUN(rings_getNote) { RETURN->v_float = GetData(SELF, API)->state.note; }

CK_DLL_MFUN(rings_setTonic) {
	RingsData* x = GetData(SELF, API);
	RETURN->v_float = SetTonicFm(x, &x->state.tonic, ARGS, -48.0f, 103.0f);
}

CK_DLL_MFUN(rings_getTonic) { RETURN->v_float = GetData(SELF, API)->state.tonic; }

CK_DLL_MFUN(rings_setFM) {
	RingsData* x = GetData(SELF, API);
	RETURN->v_float = SetTonicFm(x, &x->state.fm, ARGS, -48.0f, 48.0f);
}

CK_DLL_MFUN(rings_getFM) { RETURN->v_float = GetData(SELF, API)->state.fm; }

CK_DLL_MFUN(rings_setStructure) {
	RETURN->v_float =
	   SetClamped(&GetData(SELF, API)->patch.structure, ARGS, 0.0f, kStructureMax);
}

CK_DLL_MFUN(rings_getStructure) { RETURN->v_float = GetData(SELF, API)->patch.structure; }

CK_DLL_MFUN(rings_setBrightness) {
	RETURN->v_float = SetClamped(&GetData(SELF, API)->patch.brightness, ARGS, 0.0f, 1.0f);
}

CK_DLL_MFUN(rings_getBrightness) { RETURN->v_float = GetData(SELF, API)->patch.brightness; }

CK_DLL_MFUN(rings_setDamping) {
	RETURN->v_float =
	   SetClamped(&GetData(SELF, API)->patch.damping, ARGS, 0.0f, kDampingMax);
}

CK_DLL_MFUN(rings_getDamping) { RETURN->v_float = GetData(SELF, API)->patch.damping; }

CK_DLL_MFUN(rings_setPosition) {
	RETURN->v_float = SetClamped(&GetData(SELF, API)->patch.position, ARGS, 0.0f, 1.0f);
}

CK_DLL_MFUN(rings_getPosition) { RETURN->v_float = GetData(SELF, API)->patch.position; }

CK_DLL_MFUN(rings_setChord) {
	RingsData* x = GetData(SELF, API);
	x->state.chord =
	   std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), rings::kNumChords - 1);
	RETURN->v_int = x->state.chord;
}

CK_DLL_MFUN(rings_getChord) { RETURN->v_int = GetData(SELF, API)->state.chord; }

CK_DLL_MFUN(rings_setEasterEgg) {
	RingsData* x = GetData(SELF, API);
	x->easter_egg = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->easter_egg ? 1 : 0;
}

CK_DLL_MFUN(rings_getEasterEgg) {
	RETURN->v_int = GetData(SELF, API)->easter_egg ? 1 : 0;
}

CK_DLL_MFUN(rings_setInternalExciter) {
	RingsData* x = GetData(SELF, API);
	x->internal_exciter = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->internal_exciter ? 1 : 0;
}

CK_DLL_MFUN(rings_getInternalExciter) {
	RETURN->v_int = GetData(SELF, API)->internal_exciter ? 1 : 0;
}

CK_DLL_MFUN(rings_setAutoStrum) {
	RingsData* x = GetData(SELF, API);
	x->auto_strum = std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), 2);
	RETURN->v_int = x->auto_strum;
}

CK_DLL_MFUN(rings_getAutoStrum) { RETURN->v_int = GetData(SELF, API)->auto_strum; }

CK_DLL_MFUN(rings_strum) { GetData(SELF, API)->pending_strums++; }
