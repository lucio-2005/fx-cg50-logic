# On a computer, "import logic" loads the module that's inside MicroPython
import _logic
_logic.load(globals())
no_memory = _logic.no_memory
