# Name of the module, used in Python as "import mymodule"
MOD = logic

# Source files
SRC = module.c src/logic.c

# Version of PythonExtra+ to build for. The module works with this version and
# later ones.
PYTHONEXTRA = v1.0.0

#---

ARCH = sh4eb
MPY_DIR = .pythonextra/$(PYTHONEXTRA)
.DEFAULT_GOAL = all

include $(MPY_DIR)/py/dynruntime.mk

# Download PythonExtra+ the first time, for its headers and tools
$(MPY_DIR)/py/dynruntime.mk:
	rm -rf $(MPY_DIR)
	git -c advice.detachedHead=false clone -q --depth 1 --branch $(PYTHONEXTRA) \
	  https://github.com/lucio-2005/PythonExtra-Plus $(MPY_DIR)

# Compiler for .py files
$(SRC_MPY): | $(MPY_CROSS)
$(MPY_CROSS):
	$(MAKE) -C $(MPY_DIR)/mpy-cross
