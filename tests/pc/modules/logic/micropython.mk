# Compiles the module into MicroPython for a computer
LOGIC := $(abspath $(USERMOD_DIR)/../../../..)
SRC_USERMOD_C += $(USERMOD_DIR)/load.c $(LOGIC)/module.c $(LOGIC)/src/logic.c
CFLAGS_USERMOD += -DLOGIC_PC -I$(USERMOD_DIR) -I$(LOGIC) -std=gnu11 -Wno-error
