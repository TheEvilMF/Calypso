/* Guest addresses of the lifted EBOOT version this build is for (docs/migration106/MIGRATION_PLAN_106.md).
 * CMake TM_EBOOT_VER (0100 / 0106) defines TM_EBOOT_V0100 or TM_EBOOT_V0106. Every guest constant the
 * harness depends on belongs in the version headers; an item not yet ported to a version is left
 * undefined there, so the code that uses it compiles out instead of running at a wrong address. */
#pragma once
#include "tm_addr_v0106.h"
