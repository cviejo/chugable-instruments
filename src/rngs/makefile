CHUGIN_NAME=Rngs

mi=../../eurorack

CXX_MODULES=rngs.cpp

CC_MODULES=$(mi)/stmlib/utils/random.cc \
	$(mi)/stmlib/dsp/units.cc \
	$(mi)/rings/dsp/fm_voice.cc \
	$(mi)/rings/dsp/part.cc \
	$(mi)/rings/dsp/string_synth_part.cc \
	$(mi)/rings/dsp/string.cc \
	$(mi)/rings/dsp/resonator.cc \
	$(mi)/rings/resources.cc

FLAGS+=-I$(mi) \
	-I$(mi)/stmlib \
	-I$(mi)/rings

# Our changes to the Mutable Instruments code, see patches/README.md.
# Does nothing when already applied.
patch=../patches/rings-partials.patch
$(shell git -C $(mi) apply --check $(patch) 2>/dev/null && git -C $(mi) apply $(patch))

include ../common/makefile
