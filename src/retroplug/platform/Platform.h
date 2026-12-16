#pragma once

// Installed plugins must not depend on the source checkout, including Debug
// builds. Disk loading is an explicit developer opt-in for both Lua contexts.
#if !defined(DEBUG_SCRIPTS) && !defined(COMPILE_LUA_SCRIPTS)
#define COMPILE_LUA_SCRIPTS 1
#endif
