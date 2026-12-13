// stb_truetype implementation for tests.
//
// The client compiles this implementation inside McFont.cpp. Targets that link the
// JSON UI engine without the client (test executables, tools) need their own copy,
// because the engine only declares the stb_truetype API and never defines it.
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
