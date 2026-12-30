# Renders the wallpapers again; needs ImageMagick. Run it with "make -C tools/wallpaper".

PROGRAM = ../../build/tools/wallpaper.out
OUTPUT_DIR = ../../rootfs/pictures
SCENES = dusk night forest

.PHONY: all $(SCENES)

all: $(SCENES)

$(SCENES): $(PROGRAM)
	@mkdir -p $(OUTPUT_DIR)
	@$(PROGRAM) $@ 1280 800 3 | convert ppm:- -strip -interlace none -sampling-factor 4:2:0 -quality 86 $(OUTPUT_DIR)/$@.jpg
	@echo "--> Created:  $@.jpg"

$(PROGRAM): main.c
	@mkdir -p $(dir $@)
	@gcc -std=gnu11 -O3 -ffast-math -Wall -Wextra -o $@ $< -lm -lpthread
