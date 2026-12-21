U := luau
B := build/vm
sources := $(shell awk '/^target_sources\(Luau\.VM PRIVATE/{active=1} /^\)/{active=0} active && /\.cpp$$/{print $$1}' $(U)/Sources.cmake)
flags := -std=c++17 -O2 -DNDEBUG -fPIC -fno-math-errno -fno-exceptions -fno-rtti -fno-threadsafe-statics \
         -DLUA_USE_LONGJMP=1 '-DLUA_API=extern "C"' -DLE_BYTECODE_ONLY -I. -Iluau/VM/include -Iluau/Common/include
objects := $(addprefix $(B)/,$(sources:.cpp=.o))
$(B)/host_test: tests/bytecode_test.c $(B)/embed.o $(objects)
	@test $(words $(objects)) -eq 36
	clang -std=c11 -O2 -Wall -Wextra -Werror -I. -DLE_BYTECODE_ONLY $^ -lc++ -o $@
$(B)/VM/src/%.o: luau/VM/src/%.cpp VM.mk
	@mkdir -p $(@D)
	@clang++ $(flags) -MMD -MP -c $< -o $@
$(B)/embed.o: luau_embed.cpp luau_embed.h VM.mk
	@mkdir -p $(@D)
	clang++ $(flags) -Wall -Wextra -Werror -c $< -o $@
-include $(objects:.o=.d)
