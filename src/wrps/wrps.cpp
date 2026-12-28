#include "chugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "block.h"
#include "warps/dsp/modulator.h"

// The filter bank, the oscillator tables and the phase shifters are all computed for 96kHz.
static const int kSampleRate = 96000;
static const int kBlockSize = 60;

static const int kMaxShift = 2048;

static const char* const kAlgorithms[] = {
   "crossfade", "fold",    "diode",        "ring",           "xor",
   "compare",   "vocoder", "vocoder-slow", "vocoder-freeze",
};
static const int kLastAlgorithm = 8;

CK_DLL_CTOR(wrps_ctor);
CK_DLL_DTOR(wrps_dtor);
CK_DLL_TICKF(wrps_tick);

CK_DLL_MFUN(wrps_setAlgorithmName);
CK_DLL_MFUN(wrps_setShape);
CK_DLL_MFUN(wrps_getShape);
CK_DLL_MFUN(wrps_setEasterEgg);
CK_DLL_MFUN(wrps_getEasterEgg);

t_CKINT wrps_data_offset = 0;

struct WrpsData {
	warps::Modulator modulator;
	chugable::BlockProcessor<2, 2, kBlockSize> processor;

	t_CKFLOAT algorithm = 0.0;
	t_CKFLOAT timbre = 0.5;
	t_CKFLOAT carrier_drive = 0.5;
	t_CKFLOAT modulator_drive = 0.5;
	t_CKFLOAT note = 48.0;
	t_CKINT shape = 0;

	t_CKINT easter_egg = 0;
	t_CKFLOAT shift = 0.0;
	t_CKFLOAT phase = 0.0;
	t_CKFLOAT feedback = 0.0;
	t_CKFLOAT mix = 1.0;
};

static WrpsData* GetData(Chuck_Object* SELF, CK_DL_API API) {
	return (WrpsData*)OBJ_MEMBER_INT(SELF, wrps_data_offset);
}

// NaN keeps the current value.
template <t_CKFLOAT WrpsData::*PARAM, int MIN, int MAX>
static void SetFloat(Chuck_Object* SELF, void* ARGS, Chuck_DL_Return* RETURN, Chuck_VM*,
                     Chuck_VM_Shred*, CK_DL_API API) {
	t_CKFLOAT& param = GetData(SELF, API)->*PARAM;
	const t_CKFLOAT value = GET_NEXT_FLOAT(ARGS);

	if (!std::isnan(value)) {
		param = std::min<t_CKFLOAT>(std::max<t_CKFLOAT>(value, MIN), MAX);
	}
	RETURN->v_float = param;
}

template <t_CKFLOAT WrpsData::*PARAM>
static void GetFloat(Chuck_Object* SELF, void*, Chuck_DL_Return* RETURN, Chuck_VM*,
                     Chuck_VM_Shred*, CK_DL_API API) {
	RETURN->v_float = GetData(SELF, API)->*PARAM;
}

template <t_CKFLOAT WrpsData::*PARAM, int MIN, int MAX>
static void AddFloat(Chuck_DL_Query* QUERY, const char* name, const char* doc) {
	QUERY->add_mfun(QUERY, SetFloat<PARAM, MIN, MAX>, "float", name);
	QUERY->add_arg(QUERY, "float", "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, GetFloat<PARAM>, "float", name);
	QUERY->doc_func(QUERY, doc);
}

static void AddInt(Chuck_DL_Query* QUERY, f_mfun set, f_mfun get, const char* name,
                   const char* doc) {
	QUERY->add_mfun(QUERY, set, "int", name);
	QUERY->add_arg(QUERY, "int", "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, get, "int", name);
	QUERY->doc_func(QUERY, doc);
}

CK_DLL_QUERY(Wrps) {
	QUERY->setname(QUERY, "Wrps");

	QUERY->begin_class(QUERY, "Wrps", "UGen");
	QUERY->doc_class(
	   QUERY,
	   "Mutable Instruments Warps: cross-modulation of two signals, and a 20 band vocoder. "
	   "Inputs: chan(0) is the carrier, chan(1) the modulator. A mono source chucked to the whole "
	   "ugen feeds both. Outputs: chan(0) is the main output, chan(1) the aux output: the clean "
	   "mix of both inputs, or the internal oscillator when it's on. "
	   "Algorithms: 0 crossfade, 1 fold, 2 diode, 3 ring, 4 xor, 5 compare, 6 vocoder, "
	   "7 vocoder-slow, 8 vocoder-freeze.");

	QUERY->add_ctor(QUERY, wrps_ctor);
	QUERY->add_dtor(QUERY, wrps_dtor);

	QUERY->add_ugen_funcf(QUERY, wrps_tick, NULL, 2, 2);

	AddFloat<&WrpsData::algorithm, 0, kLastAlgorithm>(
	   QUERY, "algorithm",
	   "Algorithm, 0 to 8, morphs in between: 0 crossfade, 1 fold, 2 diode (analog ring "
	   "modulation), 3 ring (digital ring modulation), 4 xor, 5 compare, 6 vocoder, "
	   "7 vocoder-slow, 8 vocoder-freeze. The vocoder fades in from 5.4 to 5.8. From 6 to 8 its "
	   "release gets longer, and above 7.86 the current spectrum is held: sweep up to it while "
	   "the modulator is playing. The vocoder is quiet unless both drives are around 0.7 or "
	   "more.");

	QUERY->add_mfun(QUERY, wrps_setAlgorithmName, "float", "algorithm");
	QUERY->add_arg(QUERY, "string", "name");
	QUERY->doc_func(QUERY,
	                "Algorithm by name: crossfade, fold, diode, ring, xor, compare, vocoder, "
	                "vocoder-slow, vocoder-freeze. Unknown names keep the current one.");

	AddFloat<&WrpsData::timbre, 0, 1>(
	   QUERY, "timbre",
	   "Modulation parameter, 0 to 1. Crossfade: balance, 0 carrier, 1 modulator. Fold: amount. "
	   "Diode and ring: gain. Xor: amount. Compare: morphs through four comparisons. Vocoder: "
	   "formant shift, 0.5 is none. Easter egg: balance of the sidebands, 0 down, 1 up.");

	AddFloat<&WrpsData::carrier_drive, 0, 1>(
	   QUERY, "carrierDrive",
	   "Level of the carrier input, 0 to 1. About unity at 0.5, saturates above. Not used when the "
	   "internal oscillator is on, nor by the easter egg.");

	AddFloat<&WrpsData::modulator_drive, 0, 1>(
	   QUERY, "modulatorDrive",
	   "Level of the modulator input, 0 to 1. About unity at 0.5, saturates above. Not used by the "
	   "easter egg.");

	AddInt(QUERY, wrps_setShape, wrps_getShape, "shape",
	       "Internal carrier oscillator: 0 off (external carrier), 1 sine, 2 triangle, 3 saw. For "
	       "the vocoder: 1 saw, 2 pulse, 3 low-passed noise. When on, the carrier input modulates "
	       "it: phase of the sine, frequency of the others, and replaces the noise.");

	AddFloat<&WrpsData::note, 0, 127>(
	   QUERY, "note", "MIDI note of the internal oscillator, 0 to 127, fractions allowed.");

	AddInt(QUERY, wrps_setEasterEgg, wrps_getEasterEgg, "easterEgg",
	       "Frequency shifter instead of the algorithms, 0 or 1. With shape at 0 the carrier input "
	       "shifts the modulator input. With shape 1 to 3 an internal oscillator (sine, harmonics, "
	       "buzzy) shifts the sum of both inputs. The aux output has the opposite sideband.");

	AddFloat<&WrpsData::shift, -kMaxShift, kMaxShift>(
	   QUERY, "shift",
	   "Easter egg: frequency shift in Hz, -2048 to 2048. Needs shape 1 to 3, and timbre at 1 to "
	   "hear only the shifted signal.");

	AddFloat<&WrpsData::phase, 0, 1>(
	   QUERY, "phase",
	   "Easter egg: phase shift of the external carrier in turns, 0 to 1. Needs shape 0.");

	AddFloat<&WrpsData::feedback, 0, 1>(QUERY, "feedback", "Easter egg: feedback, 0 to 1.");

	AddFloat<&WrpsData::mix, 0, 1>(QUERY, "mix", "Easter egg: 0 dry to 1 wet.");

	wrps_data_offset = QUERY->add_mvar(QUERY, "int", "@wrps_data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

CK_DLL_CTOR(wrps_ctor) {
	// The parentheses zero the firmware state, which counts on being a global.
	WrpsData* x = new WrpsData();
	OBJ_MEMBER_INT(SELF, wrps_data_offset) = (t_CKINT)x;

	x->modulator.Init(kSampleRate);
	x->processor.Init(API->vm->srate(VM), kSampleRate);
}

CK_DLL_DTOR(wrps_dtor) {
	delete GetData(SELF, API);
	OBJ_MEMBER_INT(SELF, wrps_data_offset) = 0;
}

// Inverse of the curve in Modulator::ProcessEasterEgg: cubic up to 4Hz, then exponential.
static float ShiftToPot(float hertz) {
	const float ratio = std::fabs(hertz) / 4.0f;
	const float distance =
	   ratio <= 1.0f ? 0.4f * std::cbrt(ratio) : 0.4f + std::log2(ratio) * 12.0f / 180.0f;

	return 0.5f + 0.5f * std::copysign(std::min(distance, 1.0f), hertz);
}

static void UpdateParameters(WrpsData* x) {
	warps::Parameters* p = x->modulator.mutable_parameters();

	x->modulator.set_easter_egg(x->easter_egg);

	p->modulation_algorithm = x->algorithm / kLastAlgorithm;
	p->modulation_parameter = x->timbre;
	p->carrier_shape = x->shape;
	p->note = x->note;
	p->frequency_shift_pot = ShiftToPot(x->shift);
	p->phase_shift = x->phase;

	// The easter egg reuses the level knobs.
	p->channel_drive[0] = x->easter_egg ? x->feedback : x->carrier_drive;
	p->channel_drive[1] = x->easter_egg ? x->mix : x->modulator_drive;
}

static short ToShort(float sample) {
	if (std::isnan(sample)) {
		return 0;
	}
	return std::min(std::max(sample, -1.0f) * 32768.0f, 32767.0f);
}

static void Render(WrpsData* x, const float* in, float* out) {
	warps::ShortFrame input[kBlockSize];
	warps::ShortFrame output[kBlockSize];

	for (int i = 0; i < kBlockSize; i++) {
		input[i].l = ToShort(in[i * 2]);
		input[i].r = ToShort(in[i * 2 + 1]);
	}

	UpdateParameters(x);
	x->modulator.Process(input, output, kBlockSize);

	for (int i = 0; i < kBlockSize; i++) {
		out[i * 2] = output[i].l / 32768.0f;
		out[i * 2 + 1] = output[i].r / 32768.0f;
	}
}

CK_DLL_TICKF(wrps_tick) {
	WrpsData* x = GetData(SELF, API);
	const auto render = [x](const float* block_in, float* block_out) {
		Render(x, block_in, block_out);
	};

	for (t_CKUINT i = 0; i < nframes; i++) {
		x->processor.Tick(in + i * 2, out + i * 2, render);
	}

	return TRUE;
}

CK_DLL_MFUN(wrps_setAlgorithmName) {
	WrpsData* x = GetData(SELF, API);
	const std::string name = GET_NEXT_STRING_SAFE(ARGS);
	const char* const* end = kAlgorithms + kLastAlgorithm + 1;
	const char* const* found = std::find(kAlgorithms, end, name);

	if (found == end) {
		fprintf(stderr, "[Wrps]: unknown algorithm '%s'\n", name.c_str());
	} else {
		x->algorithm = found - kAlgorithms;
	}
	RETURN->v_float = x->algorithm;
}

CK_DLL_MFUN(wrps_setShape) {
	WrpsData* x = GetData(SELF, API);
	x->shape = std::min<t_CKINT>(std::max<t_CKINT>(GET_NEXT_INT(ARGS), 0), 3);
	RETURN->v_int = x->shape;
}

CK_DLL_MFUN(wrps_getShape) {
	RETURN->v_int = GetData(SELF, API)->shape;
}

CK_DLL_MFUN(wrps_setEasterEgg) {
	WrpsData* x = GetData(SELF, API);
	x->easter_egg = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->easter_egg;
}

CK_DLL_MFUN(wrps_getEasterEgg) {
	RETURN->v_int = GetData(SELF, API)->easter_egg;
}
