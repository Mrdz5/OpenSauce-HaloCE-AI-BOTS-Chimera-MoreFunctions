#pragma once

void ObLogOpen(const char* path);
void ObLogClose();
void ObLog(const char* format, ...);
