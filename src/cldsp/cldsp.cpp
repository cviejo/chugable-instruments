#include "../clds/clouds_port.h"

CK_DLL_MFUN(clds_setReverse);
CK_DLL_MFUN(clds_getReverse);

static const char* const kModeNames[] = {"granular", "stretch", "looping",
                                         "spectral", "oliverb", "resonestor"};

static const char* const kClassDoc =
   "Mutable Instruments Clouds, parasites firmware: six playback modes. Stereo out. Inputs: both "
   "are averaged into a mono signal unless stereo is 1, which keeps them separate. A mono source "
   "chucked to CldsP feeds both. Modes, with what position, size, density and texture do in "
   "each:\n"
   "granular - buffer place, grain length, grain rate, grain shape and diffusion above 0.75.\n"
   "stretch - buffer place, window size, diffusion, filter.\n"
   "looping - delay time or loop start when frozen, loop length when frozen, diffusion, filter.\n"
   "spectral - buffer place, spectrum warp, smear, bin thinning.\n"
   "oliverb - pre-delay, room size, decay, tone. pitch is the shimmer interval, reverb and feedback "
   "are modulation amount and rate, spread is diffusion, blend is dry/wet. trigger syncs the "
   "pre-delay; freeze holds the tail.\n"
   "resonestor - position shapes the noise burst from trigger, size picks the chord, density is "
   "decay and feedback, texture is tone. pitch transposes the combs, reverb spreads the burst, "
   "spread narrows or widens the stereo image, feedback detunes the combs, blend sets the burst "
   "noise and distortion. trigger starts a burst and moves to the other voice; freeze's rising "
   "edge also moves to the other voice.\n"
   "blocks 1 (default) drives the DSP in 32-frame blocks as the module does; blocks 0 processes one "
   "frame at a time at ChucK's rate, with no added latency. moduleRate 1 (default) resamples to the "
   "module's 32 kHz for its real buffer lengths and tone; moduleRate 0 keeps 32-frame blocks at "
   "ChucK's rate without resampling (brighter, shorter buffer), and has no effect with blocks 0. "
   "stereo 0 (default) averages both inputs and runs mono: cheaper and twice as long. stereo 1 "
   "processes true stereo; a mono source then matches the earlier port. lofi 1 gives the 8-bit half "
   "rate mode, four times the length, but only with blocks 1. With blocks 1 and moduleRate 1 "
   "the buffer is 1 s stereo or 2 s mono, and 4 s stereo or 8 s mono in lofi. Defaults: pitch 0 and "
   "density 0.5, so the extra modes are stable; the rest match Clds. Switching blocks, moduleRate, "
   "stereo or lofi resets the buffers: set them once at the start.";

static const CloudsConfig& Config() {
	static const CloudsConfig config = {"CldsP",
	                                    kClassDoc,
	                                    clouds::PLAYBACK_MODE_LAST,
	                                    kModeNames,
	                                    0.0f,
	                                    0.5f,
	                                    clouds::PLAYBACK_MODE_RESONESTOR};
	return config;
}

CK_DLL_QUERY(CldsP) {
	QUERY->setname(QUERY, Config().className);

	QUERY->begin_class(QUERY, Config().className, "UGen");
	QUERY->doc_class(QUERY, Config().classDoc);

	QUERY->add_ctor(QUERY, clds_ctor);
	QUERY->add_dtor(QUERY, clds_dtor);

	QUERY->add_ugen_funcf(QUERY, clds_tick, NULL, 2, 2);

	AddFloat(QUERY, "position", clds_setPosition, clds_getPosition,
	         "0 to 1. granular: place in the buffer. stretch: place in the buffer. looping: delay "
	         "time, or loop start when frozen. spectral: place in the buffer. oliverb: pre-delay. "
	         "resonestor: length and comb of the burst from trigger. NaN keeps the old value.");
	AddFloat(QUERY, "size", clds_setSize, clds_getSize,
	         "0 to 1. granular: grain length. stretch: window size. looping: loop length when "
	         "frozen. spectral: warp of the spectrum. oliverb: room size. resonestor: chord. NaN "
	         "keeps the old value.");
	AddFloat(QUERY, "pitch", clds_setPitch, clds_getPitch,
	         "Semitones, -48 to 48. granular: grain pitch. stretch: playback pitch. looping: frozen "
	         "loop pitch. spectral: spectrum shift. oliverb: shimmer interval. resonestor: "
	         "transposition of the combs, tuned by moduleRate. NaN keeps the old value.");
	AddFloat(QUERY, "density", clds_setDensity, clds_getDensity,
	         "0 to 1. granular: grain rate and overlap, 0.5 is sparse, below a regular rate, above "
	         "dense. stretch: diffusion. looping: diffusion. spectral: smear. oliverb: decay. "
	         "resonestor: decay and feedback; above about 0.75 it can howl. NaN keeps the old "
	         "value.");
	AddFloat(QUERY, "texture", clds_setTexture, clds_getTexture,
	         "0 to 1. granular: grain shape, above 0.75 also diffusion. stretch: filter, 0.5 open, "
	         "lower low-pass and higher high-pass. looping: filter. spectral: quantization and "
	         "thinning of the spectrum. oliverb: tone. resonestor: tone, lower dampens and higher "
	         "narrows. NaN keeps the old value.");
	AddFloat(QUERY, "blend", clds_setBlend, clds_getBlend,
	         "Dry/wet mix, 0 dry to 1 wet. resonestor: noise and distortion of the burst. NaN keeps "
	         "the old value.");
	AddFloat(QUERY, "spread", clds_setSpread, clds_getSpread,
	         "Stereo spread, 0 to 1: pan of the grains. stretch and looping with stereo 1: 0 keeps "
	         "the channels, 0.5 is mono, 1 swaps them. oliverb: diffusion. resonestor: separation "
	         "below 0.5 and stereo width above. NaN keeps the old value.");
	AddFloat(QUERY, "feedback", clds_setFeedback, clds_getFeedback,
	         "Feedback, 0 to 1. oliverb: modulation rate. resonestor: detunes the combs. NaN keeps "
	         "the old value.");
	AddFloat(QUERY, "reverb", clds_setReverb, clds_getReverb,
	         "Reverb amount, 0 to 1. oliverb: modulation amount. resonestor: spread of the burst. "
	         "NaN keeps the old value.");

	AddInt(QUERY, "freeze", clds_setFreeze, clds_getFreeze,
	       "1 freezes: recording stops, looping plays the frozen loop, spectral holds the current "
	       "spectrum, oliverb holds the tail. resonestor: the rising edge moves to the other voice. "
	       "0 resumes.");
	AddInt(QUERY, "reverse", clds_setReverse, clds_getReverse,
	       "1 reverses granular grains and frozen loop playback. Default 0.");
	AddInt(QUERY, "mode", clds_setMode, clds_getMode,
	       "Playback mode: 0 granular, 1 stretch, 2 looping, 3 spectral, 4 oliverb, 5 resonestor. "
	       "Default 0. Out of range values clamp to the nearest valid mode.");
	QUERY->add_mfun(QUERY, clds_setModeString, "int", "mode");
	QUERY->add_arg(QUERY, "string", "name");
	QUERY->doc_func(QUERY,
	                "Playback mode by name: granular, stretch, looping, spectral, oliverb, "
	                "resonestor. Returns the mode number. An unknown name prints to stderr and keeps "
	                "the current mode.");

	AddInt(QUERY, "blocks", clds_setBlocks, clds_getBlocks,
	       "1 (default): process 32-frame blocks through the common block engine, as the module "
	       "does. 0: process one frame per call at ChucK's rate, like the earlier port, with no "
	       "added latency. Switching resets the buffers; best set once at the start.");
	AddInt(QUERY, "moduleRate", clds_setModuleRate, clds_getModuleRate,
	       "1 (default): resample to the module's 32 kHz, giving its real buffer lengths and tone. "
	       "0: process 32-frame blocks at ChucK's rate without resampling: brighter and a shorter "
	       "buffer. No effect when blocks is 0. Switching resets the buffers.");
	AddInt(QUERY, "stereo", clds_setStereo, clds_getStereo,
	       "0 (default): average both inputs and run the DSP in mono, cheaper, with twice the "
	       "recording time. 1: process both inputs as true stereo. The output is stereo either way. "
	       "A mono source with stereo 1 is the earlier port's sound, which copied one input into "
	       "both channels. With blocks 1 and moduleRate 1: 1 s stereo or 2 s mono, 4 s or 8 s in "
	       "lofi. Switching resets the buffers.");
	AddInt(QUERY, "lofi", clds_setLofi, clds_getLofi,
	       "1: 8-bit, half rate mode with four times the buffer length. Default 0. Only takes effect "
	       "with blocks 1; unsafe with blocks 0, so ignored there. With moduleRate 1 and blocks 1: "
	       "4 s stereo or 8 s mono, against 1 s or 2 s without lofi. Switching resets the buffers.");
	AddInt(QUERY, "gate", clds_setGate, clds_getGate,
	       "Held gate, 0 or 1. Only spectral mode uses it: while high it adds glitches.");
	QUERY->add_mfun(QUERY, clds_trigger, "void", "trigger");
	QUERY->doc_func(QUERY,
	                "True for exactly one block of the DSP per call. granular: seeds a grain. "
	                "stretch: syncs and restarts the playback. looping: restarts the loop and syncs "
	                "the delay. oliverb: syncs the pre-delay. resonestor: starts a noise burst and "
	                "moves to the other voice. spectral: unused.");

	clouds_data_offset = QUERY->add_mvar(QUERY, "int", "@data", false);

	QUERY->end_class(QUERY);

	return TRUE;
}

CK_DLL_MFUN(clds_setReverse) {
	CloudsData* x = GetData(SELF, API);
	x->processor->mutable_parameters()->granular.reverse = GET_NEXT_INT(ARGS) != 0;
	RETURN->v_int = x->processor->parameters().granular.reverse ? 1 : 0;
}

CK_DLL_MFUN(clds_getReverse) {
	RETURN->v_int =
	   GetData(SELF, API)->processor->parameters().granular.reverse ? 1 : 0;
}
