# Shared rules for ports that use block.h. Set before including:
#   CHUGIN_NAME  name of the .chug
#   SOURCES      paths from the root of the repository
#   INCLUDES     paths from the root of the repository
#
# Objects go to the port's own build/ folder, so ports can build at the same time.

DEST?=/usr/local/lib/chuck

ROOT=../..
CHUG=$(CHUGIN_NAME).chug
OBJECTS=$(SOURCES:%=build/%.o)

FLAGS+=$(addprefix -I$(ROOT)/,chuck/include src/common $(INCLUDES))
FLAGS+=-O3 -DTEST -Wno-error=narrowing -fvisibility-inlines-hidden -MMD -MP

ifeq ($(shell uname -s),Darwin)
CXX=clang++
PLATFORM=-mmacosx-version-min=10.9 -arch $(shell uname -m)
FLAGS+=$(PLATFORM)
LDFLAGS+=$(PLATFORM) -shared -undefined dynamic_lookup
else
CXX=g++
FLAGS+=-D__LINUX_ALSA__ -D__PLATFORM_LINUX__ -fPIC
LDFLAGS+=-shared -fPIC -Wl,-Bsymbolic
endif

.PHONY: current mac osx linux install clean

current:
	@echo "[chugins build]: please use one of the following configurations:"
	@echo "   make linux, make mac, make osx, make clean, or make install"

mac osx linux: $(CHUG)

$(CHUG): $(OBJECTS)
	$(CXX) -o $@ $^ $(LDFLAGS)

build/%.o: $(ROOT)/%
	@mkdir -p $(@D)
	$(CXX) $(FLAGS) -c -o $@ $<

install: $(CHUG)
	mkdir -p $(DEST)
	cp $(CHUG) $(DEST)
	chmod 755 $(DEST)/$(CHUG)

clean:
	rm -rf build $(CHUG)

-include $(OBJECTS:.o=.d)
