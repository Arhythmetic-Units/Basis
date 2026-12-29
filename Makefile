SOURCES += src/plugin.cpp src/Pascal.cpp src/Hertz.cpp src/Weber.cpp src/sample.cpp src/Kirchhoff.cpp src/Ampere.cpp src/Farad.cpp src/Radian.cpp src/Coulomb.cpp src/Volt.cpp src/Henry.cpp
SOURCES += src/Manual.cpp
DISTRIBUTABLES += presets/Weber presets/Pascal presets/Kirchhoff
DISTRIBUTABLES += res presets/Hertz presets/Radian presets/Farad presets/Ampere presets/Coulomb presets/Volt presets/Henry LICENSE LICENSING.md docs/licenses

RACK_DIR ?= ../..
include $(RACK_DIR)/plugin.mk

FLAGS := $(filter-out -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include,$(FLAGS))
FLAGS += -isystem $(RACK_DIR)/include -isystem $(RACK_DIR)/dep/include
ifeq ($(ARCH_NAME),mac-arm64)
FLAGS := $(subst -mmacosx-version-min=10.9,-mmacosx-version-min=11.0,$(FLAGS))
endif

TEST_SOURCES := $(wildcard test/*.cpp) dep/Catch2/catch_amalgamated.cpp
TEST_OBJECTS := $(TEST_SOURCES:%=build/%.o)

# Catch2 requires C++14. Keep Rack's C++11 settings for plugin objects.
$(TEST_OBJECTS): CXXFLAGS := $(filter-out -std=c++11,$(CXXFLAGS)) -std=c++14 -Idep/Catch2 -DCATCH_CONFIG_PREFIX_MESSAGES
build/dep/Catch2/catch_amalgamated.cpp.o: CXXFLAGS += -DCATCH_AMALGAMATED_CUSTOM_MAIN

.PHONY: test
test: build/test/basis
	jq -e '.brand == "ArhythmeticUnits" and .name == "Basis" and .slug == "ArhythmeticUnits-Basis" and [.modules[] | [.slug, .name]] == [["Pascal", "Pascal (Compressor & Expander)"], ["Hertz", "Hertz (Acid Filter)"], ["Weber", "Weber (Tape Machine)"], ["Kirchhoff", "Kirchhoff (Stereo Mixer)"], ["Ampere", "Ampere (Coupled Function Generator)"], ["Farad", "Farad (Envelope Generator)"], ["Radian", "Radian (Phase LFO)"], ["Coulomb", "Coulomb (Rhythm Generator)"], ["Volt", "Volt (Dual Voltage Processor)"], ["Henry", "Henry (Magnetic Oscillator)"], ["PascalManual", "Pascal Manual"], ["HertzManual", "Hertz Manual"], ["WeberManual", "Weber Manual"], ["KirchhoffManual", "Kirchhoff Manual"], ["AmpereManual", "Ampere Manual"], ["FaradManual", "Farad Manual"], ["RadianManual", "Radian Manual"], ["CoulombManual", "Coulomb Manual"], ["VoltManual", "Volt Manual"], ["HenryManual", "Henry Manual"]]' plugin.json
	$(MAKE) -C docs check
	DYLD_LIBRARY_PATH="$(RACK_DIR)" LD_LIBRARY_PATH="$(RACK_DIR)" $< $(TEST_ARGS)

build/test/basis: $(TEST_OBJECTS) $(SOURCES:%=build/%.o)
	$(CXX) $^ -L$(RACK_DIR) -lRack -o $@

-include $(TEST_OBJECTS:.o=.d)
