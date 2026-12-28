GSKIT ?= $(PS2DEV)/gsKit
EE_BIN = among_ps2_v2.elf
EE_OBJS = src/main.o src/game.o src/ai.o src/net.o src/render.o

EE_INCS = -Iinclude -I$(PS2SDK)/ports/include -I$(GSKIT)/include
EE_LDFLAGS = -L$(PS2SDK)/ports/lib -L$(GSKIT)/lib
EE_LIBS = -lgskit -ldmakit -lpad -lps2ip -ldebug -lkernel -lc -lm

EE_CFLAGS = -O2 -Wall -G0

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
