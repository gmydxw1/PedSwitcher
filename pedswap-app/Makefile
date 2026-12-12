APP := pedswap
APP_SRCS := core.c
FB ?= $(HOME)/Documents/PersonalProjects/GTA6/FruitBasket
export FB
include $(FB)/sdk/app.mk
CFLAGS += -I../pedswap
APP_LIBS := -lkernel_sys -lpthread

$(B)/$(APP).elf: private CFLAGS += -Dmain=phone_main
$(B)/$(APP).elf: core.h cats.h peds.h ../pedswap/main.c $(wildcard ../pedswap/*.h) $(RT)/fbcode.h
$(B)/app.json: $(FB)/apps/author.py

# The store icon (FruitBasket's Get Apps and Installed lists): icon.png as a 128 x 128 BC7, rounded like the other
# apps'. The home screen keeps the game's Contacts glyph: a custom home icon takes one of FruitBasket's four icon
# textures, and those are all taken.
$(B)/install_gen.h: $(B)/icon.bc7
$(B)/inc_gen.h: | $(B)/app.json
$(B)/icon.bc7: icon.png $(B)/app.json
	mkdir -p $(B)
	python3 -c "import sys; sys.path.insert(0, '$(SDK_DIR)/layout'); from phonekit import picture; open('$@', 'wb').write(picture.bc7(picture.load_rgba('$<', 128, 128, 0.22)))"

.PHONY: test
test: $(B)/app_gen.h
	python3 tests/check_helpers.py
	cc -std=gnu11 -O2 -Wall -Werror -Wno-unused-function -Itests -I../pedswap -I$(RT) -I$(B) tests/test.c -o $(B)/test -lm -pthread
	./$(B)/test
