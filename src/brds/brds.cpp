#include "chugin.h"

#include "block.h"

#include "braids/macro_oscillator.h"
#include "braids/signature_waveshaper.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

CK_DLL_CTOR(brds_ctor);
CK_DLL_DTOR(brds_dtor);
CK_DLL_TICK(brds_tick);

CK_DLL_MFUN(brds_setNote);
CK_DLL_MFUN(brds_getNote);
CK_DLL_MFUN(brds_setTimbre);
CK_DLL_MFUN(brds_getTimbre);
CK_DLL_MFUN(brds_setColor);
CK_DLL_MFUN(brds_getColor);
CK_DLL_MFUN(brds_setShape);
CK_DLL_MFUN(brds_setShapeName);
CK_DLL_MFUN(brds_getShape);
CK_DLL_MFUN(brds_setBits);
CK_DLL_MFUN(brds_getBits);
CK_DLL_MFUN(brds_setRate);
CK_DLL_MFUN(brds_getRate);
CK_DLL_MFUN(brds_setSignature);
CK_DLL_MFUN(brds_getSignature);
CK_DLL_MFUN(brds_strike);

t_CKINT brds_data_offset = 0;

static const int kBlockSize = 24;
static const int kMaxHold = 24;
static const double kSampleRate = 96000.0;

// The module derives its waveshaper curve from the serial number of its chip.
static const uint32_t kSignatureSeed = 0x1ac6;

// The wave-line shape reads past its table above this value.
static const int kWaveLineMaxTimbre = 32255;

static const uint8_t kNoSync[kBlockSize] = {};

// In the order of braids::MacroOscillatorShape.
static const char* const kShapeNames[] = {
	"csaw",
	"morph",
	"saw-square",
	"sine-triangle",
	"buzz",
	"square-sub",
	"saw-sub",
	"square-sync",
	"saw-sync",
	"triple-saw",
	"triple-square",
	"triple-triangle",
	"triple-sine",
	"ring-mod",
	"saw-swarm",
	"saw-comb",
	"toy",
	"filter-lowpass",
	"filter-peak",
	"filter-bandpass",
	"filter-highpass",
	"vosim",
	"vowel",
	"vowel-fof",
	"harmonics",
	"fm",
	"feedback-fm",
	"chaotic-fm",
	"plucked",
	"bowed",
	"blown",
	"fluted",
	"bell",
	"drum",
	"kick",
	"cymbal",
	"snare",
	"wavetables",
	"wave-map",
	"wave-line",
	"wave-chord",
	"filtered-noise",
	"twin-peaks",
	"clocked-noise",
	"grain-cloud",
	"particles",
	"digital-modulation",
	"question-mark",
};

static const int kShapeCount = sizeof(kShapeNames) / sizeof(kShapeNames[0]);
static_assert(kShapeCount == braids::MACRO_OSC_SHAPE_LAST, "one name per shape");

struct BrdsData {
	braids::MacroOscillator oscillator;
	braids::SignatureWaveshaper waveshaper;
	chugable::BlockSource<1, kBlockSize> source;

	t_CKFLOAT note;
	t_CKFLOAT timbre;
	t_CKFLOAT color;
	t_CKFLOAT signature;
	t_CKINT shape;
	t_CKINT bits;

	int hold;  // frames each sample is held for
	int held_frames;
	int16_t held_sample;
	int32_t silence;  // waveshaper output for silence

	void Render(float* out);
};

void BrdsData::Render(float* out) {
	int timbre_value = timbre * 32767.0;
	if (shape == braids::MACRO_OSC_SHAPE_WAVE_LINE) {
		timbre_value = std::min(timbre_value, kWaveLineMaxTimbre);
	}

	oscillator.set_shape(static_cast<braids::MacroOscillatorShape>(shape));
	oscillator.set_parameters(timbre_value, color * 32767.0);
	oscillator.set_pitch(std::lround(note * 128.0));

	int16_t block[kBlockSize];
	oscillator.Render(kNoSync, block, kBlockSize);

	const int mask = 0xffff << (16 - bits);
	const float amount = signature * signature;

	for (int i = 0; i < kBlockSize; i++) {
		if (held_frames <= 0) {
			held_sample = block[i] & mask;
			held_frames = hold;
		}
		held_frames--;

		// The curve isn't zero at zero, which would leave an offset under every decayed sound.
		const int32_t warped = waveshaper.Transform(held_sample) - silence;
		out[i] = (held_sample + (warped - held_sample) * amount) / 32768.0f;
	}
}

static BrdsData* GetData(Chuck_Object* SELF, CK_DL_API API) {
	return (BrdsData*)OBJ_MEMBER_INT(SELF, brds_data_offset);
}

// NaN ends up at `low`.
static t_CKFLOAT Clamp(t_CKFLOAT value, t_CKFLOAT low, t_CKFLOAT high) {
	return value > low ? std::min(value, high) : low;
}

static t_CKINT ClampInt(t_CKINT value, t_CKINT low, t_CKINT high) {
	return std::max(low, std::min(value, high));
}

static std::string ShapeDoc() {
	std::string doc = "Set the shape by number, 0 to 47. Changing the shape also strikes it. Shapes: ";
	for (int i = 0; i < kShapeCount; i++) {
		doc += (i ? ", " : "") + std::to_string(i) + " " + kShapeNames[i];
	}
	return doc + ".";
}

CK_DLL_QUERY(Brds) {
	QUERY->setname(QUERY, "Brds");

	QUERY->begin_class(QUERY, "Brds", "UGen");
	QUERY->doc_class(QUERY,
	                 "Port of Mutable Instruments Braids, a digital oscillator with 48 shapes: "
	                 "classic waveforms, formants and vowels, FM, physical models, drums, "
	                 "wavetables and noise. Each shape gives timbre and color its own meaning. "
	                 "It has no envelope, so most shapes sound until you turn them down. Some carry DC, "
	                 "square-sub, vosim and plucked the most, as on the module.");

	QUERY->add_ctor(QUERY, brds_ctor);
	QUERY->add_dtor(QUERY, brds_dtor);

	QUERY->add_ugen_func(QUERY, brds_tick, NULL, 0, 1);

	QUERY->add_mfun(QUERY, brds_setNote, "float", "note");
	QUERY->add_arg(QUERY, "float", "note");
	QUERY->doc_func(QUERY, "Set the pitch as a MIDI note, 0 to 127, fractions allowed.");
	QUERY->add_mfun(QUERY, brds_getNote, "float", "note");
	QUERY->doc_func(QUERY, "Get the pitch as a MIDI note.");

	QUERY->add_mfun(QUERY, brds_setTimbre, "float", "timbre");
	QUERY->add_arg(QUERY, "float", "timbre");
	QUERY->doc_func(QUERY,
	                "Set the first parameter of the shape, 0 to 1. For example the vowel for "
	                "vowel, the bow or breath for bowed, blown and fluted, the decay for bell, "
	                "drum and kick.");
	QUERY->add_mfun(QUERY, brds_getTimbre, "float", "timbre");
	QUERY->doc_func(QUERY, "Get the first parameter of the shape.");

	QUERY->add_mfun(QUERY, brds_setColor, "float", "color");
	QUERY->add_arg(QUERY, "float", "color");
	QUERY->doc_func(QUERY,
	                "Set the second parameter of the shape, 0 to 1. For example the formant shift "
	                "for vowel, the bow position for bowed, the chord for wave-chord.");
	QUERY->add_mfun(QUERY, brds_getColor, "float", "color");
	QUERY->doc_func(QUERY, "Get the second parameter of the shape.");

	QUERY->add_mfun(QUERY, brds_setShape, "int", "shape");
	QUERY->add_arg(QUERY, "int", "shape");
	QUERY->doc_func(QUERY, ShapeDoc().c_str());
	QUERY->add_mfun(QUERY, brds_setShapeName, "int", "shape");
	QUERY->add_arg(QUERY, "string", "name");
	QUERY->doc_func(QUERY,
	                "Set the shape by name, e.g. \"vowel\", and get its number. An unknown name "
	                "prints an error and keeps the current shape.");
	QUERY->add_mfun(QUERY, brds_getShape, "int", "shape");
	QUERY->doc_func(QUERY, "Get the number of the shape.");

	QUERY->add_mfun(QUERY, brds_strike, "void", "strike");
	QUERY->doc_func(QUERY,
	                "Trigger the sound. Plays a note on plucked, bell, drum, kick and snare, "
	                "restarts bowed, blown and fluted, and adds a random consonant to vowel.");

	QUERY->add_mfun(QUERY, brds_setBits, "int", "bits");
	QUERY->add_arg(QUERY, "int", "bits");
	QUERY->doc_func(QUERY,
	                "Set the bit depth, 2 to 16. Samples are rounded down as on the module, so "
	                "low values add some DC offset.");
	QUERY->add_mfun(QUERY, brds_getBits, "int", "bits");
	QUERY->doc_func(QUERY, "Get the bit depth.");

	QUERY->add_mfun(QUERY, brds_setRate, "float", "rate");
	QUERY->add_arg(QUERY, "float", "hz");
	QUERY->doc_func(QUERY,
	                "Set the rate of the sample and hold in Hz, 4000 to 96000, where 96000 is off. "
	                "It moves to the nearest 96000 / n, which is the value returned.");
	QUERY->add_mfun(QUERY, brds_getRate, "float", "rate");
	QUERY->doc_func(QUERY, "Get the rate of the sample and hold in Hz.");

	QUERY->add_mfun(QUERY, brds_setSignature, "float", "signature");
	QUERY->add_arg(QUERY, "float", "amount");
	QUERY->doc_func(QUERY,
	                "Set the amount of the signature waveshaper, 0 to 1: the distortion that is "
	                "different on every module. Here all instances share one curve.");
	QUERY->add_mfun(QUERY, brds_getSignature, "float", "signature");
	QUERY->doc_func(QUERY, "Get the amount of the signature waveshaper.");

	brds_data_offset = QUERY->add_mvar(QUERY, "int", "@brds_data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

CK_DLL_CTOR(brds_ctor) {
	// The () matters: the firmware expects its objects to start out zeroed.
	BrdsData* x = new BrdsData();
	OBJ_MEMBER_INT(SELF, brds_data_offset) = (t_CKINT)x;

	x->oscillator.Init();
	x->waveshaper.Init(kSignatureSeed);
	x->silence = x->waveshaper.Transform(0);
	x->source.Init(API->vm->srate(VM), kSampleRate);

	x->note = 60.0;
	x->timbre = 0.5;
	x->color = 0.5;
	x->bits = 16;
	x->hold = 1;
}

CK_DLL_DTOR(brds_dtor) {
	delete GetData(SELF, API);
	OBJ_MEMBER_INT(SELF, brds_data_offset) = 0;
}

CK_DLL_TICK(brds_tick) {
	BrdsData* x = GetData(SELF, API);
	x->source.Tick(out, [x](float* block) { x->Render(block); });
	return TRUE;
}

CK_DLL_MFUN(brds_setNote) {
	RETURN->v_float = GetData(SELF, API)->note = Clamp(GET_NEXT_FLOAT(ARGS), 0.0, 127.0);
}

CK_DLL_MFUN(brds_getNote) {
	RETURN->v_float = GetData(SELF, API)->note;
}

CK_DLL_MFUN(brds_setTimbre) {
	RETURN->v_float = GetData(SELF, API)->timbre = Clamp(GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(brds_getTimbre) {
	RETURN->v_float = GetData(SELF, API)->timbre;
}

CK_DLL_MFUN(brds_setColor) {
	RETURN->v_float = GetData(SELF, API)->color = Clamp(GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(brds_getColor) {
	RETURN->v_float = GetData(SELF, API)->color;
}

CK_DLL_MFUN(brds_setShape) {
	RETURN->v_int = GetData(SELF, API)->shape = ClampInt(GET_NEXT_INT(ARGS), 0, kShapeCount - 1);
}

CK_DLL_MFUN(brds_setShapeName) {
	BrdsData* x = GetData(SELF, API);
	Chuck_String* arg = GET_NEXT_STRING(ARGS);
	const char* name = arg ? API->object->str(arg) : "";

	const char* const* end = kShapeNames + kShapeCount;
	const char* const* found = std::find_if(
	   kShapeNames, end, [name](const char* other) { return !std::strcmp(name, other); });

	if (found == end) {
		fprintf(stderr, "[Brds]: unknown shape \"%s\"\n", name);
	} else {
		x->shape = found - kShapeNames;
	}
	RETURN->v_int = x->shape;
}

CK_DLL_MFUN(brds_getShape) {
	RETURN->v_int = GetData(SELF, API)->shape;
}

CK_DLL_MFUN(brds_strike) {
	GetData(SELF, API)->oscillator.Strike();
}

CK_DLL_MFUN(brds_setBits) {
	RETURN->v_int = GetData(SELF, API)->bits = ClampInt(GET_NEXT_INT(ARGS), 2, 16);
}

CK_DLL_MFUN(brds_getBits) {
	RETURN->v_int = GetData(SELF, API)->bits;
}

CK_DLL_MFUN(brds_setRate) {
	BrdsData* x = GetData(SELF, API);
	const t_CKFLOAT rate = Clamp(GET_NEXT_FLOAT(ARGS), kSampleRate / kMaxHold, kSampleRate);
	x->hold = std::lround(kSampleRate / rate);
	RETURN->v_float = kSampleRate / x->hold;
}

CK_DLL_MFUN(brds_getRate) {
	RETURN->v_float = kSampleRate / GetData(SELF, API)->hold;
}

CK_DLL_MFUN(brds_setSignature) {
	RETURN->v_float = GetData(SELF, API)->signature = Clamp(GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(brds_getSignature) {
	RETURN->v_float = GetData(SELF, API)->signature;
}
