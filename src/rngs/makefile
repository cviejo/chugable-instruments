CHUGIN_NAME=Rngs

SOURCES=src/rngs/rngs.cpp \
	eurorack/stmlib/utils/random.cc \
	eurorack/stmlib/dsp/units.cc \
	eurorack/rings/dsp/fm_voice.cc \
	eurorack/rings/dsp/part.cc \
	eurorack/rings/dsp/string_synth_part.cc \
	eurorack/rings/dsp/string.cc \
	eurorack/rings/dsp/resonator.cc \
	eurorack/rings/resources.cc

INCLUDES=eurorack

# Our changes to the Mutable Instruments code, see patches/README.md.
# Does nothing when already applied.
patch=../patches/rings-partials.patch
$(shell git -C ../../eurorack apply --check $(patch) 2>/dev/null && git -C ../../eurorack apply $(patch))

include ../common/port.mk
