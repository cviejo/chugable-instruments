#ifndef CHUGABLE_CLOUDS_PORT_H_
#define CHUGABLE_CLOUDS_PORT_H_

#include "chugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "block.h"
#include "clouds/dsp/granular_processor.h"

struct CloudsConfig {
	const char* className;
	const char* classDoc;
	int modeCount;
	const char* const* modeNames;
	float defaultPitch;
	float defaultDensity;
	int resonestorMode;  // -1 for ports without Resonestor
};

static const int kMemLen = 118784;
static const int kCcmLen = 65536 - 128;

static const CloudsConfig& Config();

struct CloudsData {
	clouds::GranularProcessor* processor;
	uint8_t* block_mem;
	uint8_t* block_ccm;
	chugable::BlockProcessor<1, 2, 32> mono_blocks;
	chugable::BlockProcessor<2, 2, 32> stereo_blocks;
	double host_rate;
	float rate_compensation;
	bool blocks;
	bool module_rate;
	bool stereo;
	bool lofi;
	bool gate;
	bool trigger_pending;
	bool format_dirty;
};

static t_CKINT clouds_data_offset = 0;

static CloudsData* GetData(Chuck_Object* SELF, CK_DL_API API) {
	return (CloudsData*)OBJ_MEMBER_INT(SELF, clouds_data_offset);
}

// NaN keeps the current value.
static t_CKFLOAT Store(float* field, t_CKFLOAT value, t_CKFLOAT low, t_CKFLOAT high) {
	if (!std::isnan(value)) {
		*field = static_cast<float>(std::min<t_CKFLOAT>(std::max<t_CKFLOAT>(value, low), high));
	}
	return *field;
}

static short ToShort(float sample) {
	if (std::isnan(sample)) {
		return 0;
	}
	return static_cast<short>(std::min(std::max(sample, -1.0f), 1.0f) * 32767.0f);
}

static void AddFloat(Chuck_DL_Query* QUERY, const char* name, f_mfun set, f_mfun get,
                     const char* doc) {
	QUERY->add_mfun(QUERY, set, "float", name);
	QUERY->add_arg(QUERY, "float", "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, get, "float", name);
	QUERY->doc_func(QUERY, doc);
}

static void AddInt(Chuck_DL_Query* QUERY, const char* name, f_mfun set, f_mfun get,
                   const char* doc) {
	QUERY->add_mfun(QUERY, set, "int", name);
	QUERY->add_arg(QUERY, "int", "value");
	QUERY->doc_func(QUERY, doc);

	QUERY->add_mfun(QUERY, get, "int", name);
	QUERY->doc_func(QUERY, doc);
}

// The constructor and a switch reset both need the same buffer sizes and zeroed state.
static void InitProcessor(CloudsData* x) {
	memset(x->processor, 0, sizeof(*x->processor));
	x->processor->Init(x->block_mem, kMemLen, x->block_ccm, kCcmLen);
}

// Re-init the whole processor: Prepare alone leaves fb_, the filters and resampler history.
static void ResetProcessor(CloudsData* x) {
	const clouds::Parameters parameters = x->processor->parameters();
	const clouds::PlaybackMode mode = x->processor->playback_mode();

	InitProcessor(x);
	*x->processor->mutable_parameters() = parameters;
	x->processor->set_playback_mode(mode);
	x->processor->set_num_channels(x->stereo ? 2 : 1);
	x->processor->set_low_fidelity(x->lofi && x->blocks);
}

static void UpdateFormat(CloudsData* x) {
	ResetProcessor(x);
	if (!x->blocks) {
		return;
	}

	const double native_rate = x->module_rate ? 32000.0 : x->host_rate;
	if (x->stereo) {
		x->stereo_blocks.Init(x->host_rate, native_rate);
	} else {
		x->mono_blocks.Init(x->host_rate, native_rate);
	}
}

static void UpdateControlParameters(CloudsData* x) {
	clouds::Parameters* parameters = x->processor->mutable_parameters();
	parameters->gate = x->gate;
	parameters->trigger = x->trigger_pending;
	x->trigger_pending = false;
}

static bool CompensateResonestor(CloudsData* x) {
	return Config().resonestorMode >= 0 && x->blocks && !x->module_rate &&
	       static_cast<int>(x->processor->playback_mode()) == Config().resonestorMode;
}

template <int INS>
static void RenderBlock(CloudsData* x, const float* in, float* out) {
	clouds::ShortFrame input[clouds::kMaxBlockSize];
	clouds::ShortFrame output[clouds::kMaxBlockSize];
	const int size = static_cast<int>(clouds::kMaxBlockSize);

	for (int i = 0; i < size; i++) {
		if (INS == 1) {
			const short sample = ToShort(in[i]);
			input[i].l = sample;
			input[i].r = sample;
		} else {
			input[i].l = ToShort(in[i * 2]);
			input[i].r = ToShort(in[i * 2 + 1]);
		}
	}

	UpdateControlParameters(x);
	clouds::Parameters* parameters = x->processor->mutable_parameters();
	const float pitch = parameters->pitch;
	const bool compensate = CompensateResonestor(x);
	if (compensate) {
		parameters->pitch = pitch + x->rate_compensation;
	}

	x->processor->Prepare();
	x->processor->Process(input, output, size);

	if (compensate) {
		parameters->pitch = pitch;
	}

	for (int i = 0; i < size; i++) {
		out[i * 2] = output[i].l / 32768.0f;
		out[i * 2 + 1] = output[i].r / 32768.0f;
	}
}

template <int INS>
static void RenderFrame(CloudsData* x, const float* in, float* out) {
	clouds::ShortFrame input;
	clouds::ShortFrame output;

	if (INS == 1) {
		const short sample = ToShort(0.5f * (in[0] + in[1]));
		input.l = sample;
		input.r = sample;
	} else {
		input.l = ToShort(in[0]);
		input.r = ToShort(in[1]);
	}

	UpdateControlParameters(x);
	x->processor->Prepare();
	x->processor->Process(&input, &output, 1);

	out[0] = output.l / 32768.0f;
	out[1] = output.r / 32768.0f;
}

CK_DLL_CTOR(clds_ctor);
CK_DLL_DTOR(clds_dtor);
CK_DLL_TICKF(clds_tick);

CK_DLL_MFUN(clds_setPosition);
CK_DLL_MFUN(clds_getPosition);
CK_DLL_MFUN(clds_setSize);
CK_DLL_MFUN(clds_getSize);
CK_DLL_MFUN(clds_setPitch);
CK_DLL_MFUN(clds_getPitch);
CK_DLL_MFUN(clds_setDensity);
CK_DLL_MFUN(clds_getDensity);
CK_DLL_MFUN(clds_setTexture);
CK_DLL_MFUN(clds_getTexture);
CK_DLL_MFUN(clds_setBlend);
CK_DLL_MFUN(clds_getBlend);
CK_DLL_MFUN(clds_setSpread);
CK_DLL_MFUN(clds_getSpread);
CK_DLL_MFUN(clds_setFeedback);
CK_DLL_MFUN(clds_getFeedback);
CK_DLL_MFUN(clds_setReverb);
CK_DLL_MFUN(clds_getReverb);
CK_DLL_MFUN(clds_setFreeze);
CK_DLL_MFUN(clds_getFreeze);
CK_DLL_MFUN(clds_setMode);
CK_DLL_MFUN(clds_getMode);
CK_DLL_MFUN(clds_setModeString);
CK_DLL_MFUN(clds_setBlocks);
CK_DLL_MFUN(clds_getBlocks);
CK_DLL_MFUN(clds_setModuleRate);
CK_DLL_MFUN(clds_getModuleRate);
CK_DLL_MFUN(clds_setStereo);
CK_DLL_MFUN(clds_getStereo);
CK_DLL_MFUN(clds_setLofi);
CK_DLL_MFUN(clds_getLofi);
CK_DLL_MFUN(clds_setGate);
CK_DLL_MFUN(clds_getGate);
CK_DLL_MFUN(clds_trigger);

CK_DLL_CTOR(clds_ctor) {
	CloudsData* x = new CloudsData();
	OBJ_MEMBER_INT(SELF, clouds_data_offset) = (t_CKINT)x;

	x->host_rate = API->vm->srate(VM);
	x->blocks = true;
	x->module_rate = true;
	x->stereo = false;
	x->lofi = false;
	x->gate = false;
	x->trigger_pending = false;
	x->format_dirty = false;

	x->block_mem = new uint8_t[kMemLen]();
	x->block_ccm = new uint8_t[kCcmLen]();
	x->processor = new clouds::GranularProcessor();
	InitProcessor(x);

	// The kernels are built once here; switching rates later reuses their storage.
	x->mono_blocks.Init(x->host_rate, 32000.0);
	x->stereo_blocks.Init(x->host_rate, 32000.0);

	x->processor->set_bypass(false);
	x->processor->set_silence(false);
	x->processor->set_num_channels(1);
	x->processor->set_low_fidelity(false);
	x->processor->set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);

	clouds::Parameters* parameters = x->processor->mutable_parameters();
	parameters->position = 0.5f;
	parameters->size = 0.5f;
	parameters->pitch = Config().defaultPitch;
	parameters->density = Config().defaultDensity;
	parameters->texture = 0.5f;
	parameters->dry_wet = 1.0f;
	parameters->stereo_spread = 0.5f;
	parameters->feedback = 0.0f;
	parameters->reverb = 0.0f;
	parameters->freeze = false;
	parameters->trigger = false;
	parameters->gate = false;

	x->rate_compensation =
	   static_cast<float>(12.0 * std::log2(32000.0 / x->host_rate));
}

CK_DLL_DTOR(clds_dtor) {
	CloudsData* x = GetData(SELF, API);
	delete x->processor;
	delete[] x->block_mem;
	delete[] x->block_ccm;
	delete x;
	OBJ_MEMBER_INT(SELF, clouds_data_offset) = 0;
}

CK_DLL_TICKF(clds_tick) {
	CloudsData* x = GetData(SELF, API);

	if (x->format_dirty) {
		x->format_dirty = false;
		UpdateFormat(x);
	}

	if (!x->blocks) {
		if (x->stereo) {
			for (t_CKUINT i = 0; i < nframes; i++) {
				RenderFrame<2>(x, in + i * 2, out + i * 2);
			}
		} else {
			for (t_CKUINT i = 0; i < nframes; i++) {
				RenderFrame<1>(x, in + i * 2, out + i * 2);
			}
		}
		return TRUE;
	}

	if (x->stereo) {
		const auto render = [x](const float* block_in, float* block_out) {
			RenderBlock<2>(x, block_in, block_out);
		};
		for (t_CKUINT i = 0; i < nframes; i++) {
			x->stereo_blocks.Tick(in + i * 2, out + i * 2, render);
		}
	} else {
		const auto render = [x](const float* block_in, float* block_out) {
			RenderBlock<1>(x, block_in, block_out);
		};
		for (t_CKUINT i = 0; i < nframes; i++) {
			const float mono = 0.5f * (in[i * 2] + in[i * 2 + 1]);
			x->mono_blocks.Tick(&mono, out + i * 2, render);
		}
	}

	return TRUE;
}

CK_DLL_MFUN(clds_setPosition) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->position,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getPosition) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().position;
}

CK_DLL_MFUN(clds_setSize) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->size,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getSize) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().size;
}

CK_DLL_MFUN(clds_setPitch) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->pitch,
	                        GET_NEXT_FLOAT(ARGS), -48.0, 48.0);
}

CK_DLL_MFUN(clds_getPitch) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().pitch;
}

CK_DLL_MFUN(clds_setDensity) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->density,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getDensity) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().density;
}

CK_DLL_MFUN(clds_setTexture) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->texture,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getTexture) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().texture;
}

CK_DLL_MFUN(clds_setBlend) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->dry_wet,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getBlend) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().dry_wet;
}

CK_DLL_MFUN(clds_setSpread) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->stereo_spread,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getSpread) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().stereo_spread;
}

CK_DLL_MFUN(clds_setFeedback) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->feedback,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getFeedback) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().feedback;
}

CK_DLL_MFUN(clds_setReverb) {
	RETURN->v_float = Store(&GetData(SELF, API)->processor->mutable_parameters()->reverb,
	                        GET_NEXT_FLOAT(ARGS), 0.0, 1.0);
}

CK_DLL_MFUN(clds_getReverb) {
	RETURN->v_float = GetData(SELF, API)->processor->parameters().reverb;
}

CK_DLL_MFUN(clds_setFreeze) {
	CloudsData* x = GetData(SELF, API);
	x->processor->mutable_parameters()->freeze = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->processor->parameters().freeze ? 1 : 0;
}

CK_DLL_MFUN(clds_getFreeze) {
	RETURN->v_int = GetData(SELF, API)->processor->parameters().freeze ? 1 : 0;
}

CK_DLL_MFUN(clds_setMode) {
	CloudsData* x = GetData(SELF, API);
	const int last = Config().modeCount - 1;
	const int mode = static_cast<int>(
	   std::max<t_CKINT>(0, std::min<t_CKINT>(last, GET_NEXT_INT(ARGS))));
	x->processor->set_playback_mode(static_cast<clouds::PlaybackMode>(mode));
	RETURN->v_int = mode;
}

CK_DLL_MFUN(clds_getMode) {
	RETURN->v_int = static_cast<int>(GetData(SELF, API)->processor->playback_mode());
}

CK_DLL_MFUN(clds_setModeString) {
	CloudsData* x = GetData(SELF, API);
	const std::string name = GET_NEXT_STRING_SAFE(ARGS);
	int mode = static_cast<int>(x->processor->playback_mode());
	bool found = false;

	for (int i = 0; i < Config().modeCount; i++) {
		if (name == Config().modeNames[i]) {
			mode = i;
			found = true;
			break;
		}
	}
	if (found) {
		x->processor->set_playback_mode(static_cast<clouds::PlaybackMode>(mode));
	} else {
		fprintf(stderr, "[%s]: unknown mode '%s', keeping '%s'\n", Config().className,
		        name.c_str(), Config().modeNames[mode]);
	}
	RETURN->v_int = mode;
}

CK_DLL_MFUN(clds_setBlocks) {
	CloudsData* x = GetData(SELF, API);
	const bool value = GET_NEXT_INT(ARGS) != 0;
	if (value != x->blocks) {
		x->blocks = value;
		x->format_dirty = true;
	}
	RETURN->v_int = x->blocks ? 1 : 0;
}

CK_DLL_MFUN(clds_getBlocks) {
	RETURN->v_int = GetData(SELF, API)->blocks ? 1 : 0;
}

CK_DLL_MFUN(clds_setModuleRate) {
	CloudsData* x = GetData(SELF, API);
	const bool value = GET_NEXT_INT(ARGS) != 0;
	if (value != x->module_rate) {
		x->module_rate = value;
		x->format_dirty = true;
	}
	RETURN->v_int = x->module_rate ? 1 : 0;
}

CK_DLL_MFUN(clds_getModuleRate) {
	RETURN->v_int = GetData(SELF, API)->module_rate ? 1 : 0;
}

CK_DLL_MFUN(clds_setStereo) {
	CloudsData* x = GetData(SELF, API);
	const bool value = GET_NEXT_INT(ARGS) != 0;
	if (value != x->stereo) {
		x->stereo = value;
		x->format_dirty = true;
	}
	RETURN->v_int = x->stereo ? 1 : 0;
}

CK_DLL_MFUN(clds_getStereo) {
	RETURN->v_int = GetData(SELF, API)->stereo ? 1 : 0;
}

CK_DLL_MFUN(clds_setLofi) {
	CloudsData* x = GetData(SELF, API);
	const bool value = GET_NEXT_INT(ARGS) != 0;
	if (value != x->lofi) {
		x->lofi = value;
		x->format_dirty = true;
	}
	RETURN->v_int = x->lofi ? 1 : 0;
}

CK_DLL_MFUN(clds_getLofi) {
	RETURN->v_int = GetData(SELF, API)->lofi ? 1 : 0;
}

CK_DLL_MFUN(clds_setGate) {
	CloudsData* x = GetData(SELF, API);
	x->gate = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->gate ? 1 : 0;
}

CK_DLL_MFUN(clds_getGate) {
	RETURN->v_int = GetData(SELF, API)->gate ? 1 : 0;
}

CK_DLL_MFUN(clds_trigger) {
	GetData(SELF, API)->trigger_pending = true;
}

#endif  // CHUGABLE_CLOUDS_PORT_H_
