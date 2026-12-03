#pragma once

#include <stddef.h>

namespace Diagnostics {
void printHelp();
bool command(char *const *tokens, size_t count);
} // namespace Diagnostics
