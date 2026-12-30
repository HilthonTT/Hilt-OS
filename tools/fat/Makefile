LIBS_DIR = ../../src/libs
SOURCES = main.c $(LIBS_DIR)/fat/fat.c $(LIBS_DIR)/fat/fat_write.c
HEADERS = $(wildcard $(LIBS_DIR)/fat/*.h $(LIBS_DIR)/core/*.h)

.PHONY: all clean

all: $(BUILD_DIR)/tools/fat.out

$(BUILD_DIR)/tools/fat.out: $(SOURCES) $(HEADERS)
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) -I$(LIBS_DIR) -o $@ $(SOURCES)
	@echo "--> Created:  tools/fat.out"

clean:
	@rm -f $(BUILD_DIR)/tools/fat.out
