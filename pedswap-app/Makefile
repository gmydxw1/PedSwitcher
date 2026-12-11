APP := pedswap
APP_SRCS := core.c
FB ?= $(HOME)/Projects/FruitBasket-hotswap
export FB
include $(FB)/sdk/app.mk
CFLAGS += -I../pedswap
APP_LIBS := -lkernel_sys -lpthread

# The store icon (FruitBasket's Get Apps and Installed lists): icon.png as a 128 x 128 BC7, rounded like the other
# apps'. The home screen keeps the game's Contacts glyph: a custom home icon takes one of FruitBasket's four icon
# textures, and those are all taken.
$(B)/install_gen.h: $(B)/icon.bc7
$(B)/icon.bc7: icon.png
	mkdir -p $(B)
	python3 -c "import sys; sys.path.insert(0, '$(SDK_DIR)/layout'); from phonekit import picture; open('$@', 'wb').write(picture.bc7(picture.load_rgba('$<', 128, 128, 0.22)))"
