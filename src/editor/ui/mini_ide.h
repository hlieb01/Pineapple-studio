#pragma once
#include <cstddef>

// The text buffer is edited in place. The adjacent view is highlighted live.
void DrawCodeEditor(char* buffer,size_t capacity);
