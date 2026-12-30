# Draws the fonts of the desktop again; needs libfreetype-dev, fonts-inter and
# fonts-jetbrains-mono. Run it with "make -C tools/font". The order of the fonts is the
# one of the FontId enum.

FONT_DIR = /usr/share/fonts
INTER = $(FONT_DIR)/opentype/inter/Inter
MONO = $(FONT_DIR)/truetype/jetbrains-mono/JetBrainsMono
OUTPUT = ../../src/kernel/assets/fonts.bin
FONTS = $(INTER)-SemiBold.otf:11:1 $(INTER)-Medium.otf:12 $(INTER)-Medium.otf:14 $(INTER)-SemiBold.otf:14 \
	$(INTER)-Medium.otf:20 $(INTER)-Regular.otf:27 $(MONO)-Medium.ttf:13

.PHONY: all

all:
	@mkdir -p ../../build/tools
	@gcc -std=c11 -Wall -Wextra -o ../../build/tools/font.out main.c $$(pkg-config --cflags --libs freetype2)
	@../../build/tools/font.out $(OUTPUT) $(FONTS)
	@echo "--> Created:  $(OUTPUT)"
