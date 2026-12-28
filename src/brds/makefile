CHUGIN_NAME=Brds

SOURCES=src/brds/brds.cpp \
	eurorack/braids/analog_oscillator.cc \
	eurorack/braids/digital_oscillator.cc \
	eurorack/braids/macro_oscillator.cc \
	eurorack/braids/resources.cc \
	eurorack/stmlib/utils/random.cc

INCLUDES=eurorack

# the fixed-point code relies on integers wrapping around, like on the module
FLAGS+=-fwrapv

include ../common/port.mk
