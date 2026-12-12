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

# The icon (home screen and FruitBasket's lists) comes from layout.py's App(icon=...)
$(B)/app.json: icon.png

.PHONY: test
test: $(B)/app_gen.h
	python3 tests/check_helpers.py
	cc -std=gnu11 -O2 -Wall -Werror -Wno-unused-function -Itests -I../pedswap -I$(RT) -I$(B) tests/test.c -o $(B)/test -lm -pthread
	./$(B)/test
