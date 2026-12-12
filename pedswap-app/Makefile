APP := pedswap
APP_SRCS := core.c
FB ?= $(HOME)/Projects/FruitBasket-hotswap
export FB
include $(FB)/sdk/app.mk
CFLAGS += -I../pedswap
APP_LIBS := -lkernel_sys -lpthread

# The icon (home screen and FruitBasket's lists) comes from layout.py's App(icon=...)
$(B)/app.json: icon.png
