# Link all translation units, including the static architecture registrations.
NAM_ROOT = .build/deps/Core
NAM_DEPS = .build/deps/.ready
NAM_FLAGS = -std=c++20 -O3 -arch $(ARCH) -mmacosx-version-min=14.0 -DNDEBUG \
            -DNAM_ENABLE_A2_FAST -DNAM_SAMPLE_FLOAT -DEIGEN_MPL2_ONLY \
            -isystem $(NAM_ROOT) -isystem $(NAM_ROOT)/Dependencies/nlohmann -isystem .build/deps/Eigen
NAM_UNITS = activations container conv1d convnet dsp get_dsp linear lstm nam_file ring_buffer \
            sequential standard/a2/model util wav wavenet/model wavenet/slimmable
NAM_OBJ = $(addprefix .build/nam-core/,$(addsuffix .o,$(NAM_UNITS)))

$(NAM_DEPS): Tools/prepare_nam.sh
	sh Tools/prepare_nam.sh

.build/nam-core/%.o: $(NAM_DEPS) Tools/nam.mk
	@mkdir -p $(@D)
	clang++ $(NAM_FLAGS) -c $(NAM_ROOT)/NAM/$*.cpp -o $@

.build/Amp.o: Sources/Amp.cpp Sources/Amp.hpp Sources/Jam.hpp Sources/Bridge.h $(NAM_DEPS) Tools/nam.mk
	clang++ $(NAM_FLAGS) -Wall -Wextra -c $< -o $@

.PHONY: nam-core
nam-core: $(NAM_OBJ)
