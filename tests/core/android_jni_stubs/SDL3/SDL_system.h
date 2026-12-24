#pragma once
// Test-only substitutes for SDL's Android entry points. The actual bridge is
// compiled and exercised with a desktop JVM, not a simulated JNI interface.
extern "C" void* SDL_GetAndroidJNIEnv();
extern "C" void* SDL_GetAndroidActivity();
