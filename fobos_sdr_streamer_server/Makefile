.PHONY: all clean-custom

all: main.c fobos_sdr_streamer_server.c fobos_sdr_streamer_server.h
	gcc main.c fobos_sdr_streamer_server.c -o fobos_sdr_streamer_server -lfobos_sdr -O3

clean: clean-custom
	rm fobos_sdr_streamer_server -rf
