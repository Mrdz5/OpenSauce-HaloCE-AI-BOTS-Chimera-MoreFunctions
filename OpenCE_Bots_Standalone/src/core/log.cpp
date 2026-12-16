#include "log.h"
#include <stdarg.h>
#include <stdio.h>

static FILE* g_log = nullptr;

void ObLogOpen(const char* path)
{
	if(g_log)
		return;
	fopen_s(&g_log, path, "a");
	if(g_log)
	{
		fprintf(g_log, "===== OpenCE Bots Standalone =====\n");
		fflush(g_log);
	}
}

void ObLogClose()
{
	if(g_log)
	{
		fprintf(g_log, "===== end =====\n");
		fflush(g_log);
		fclose(g_log);
		g_log = nullptr;
	}
}

void ObLog(const char* format, ...)
{
	if(!g_log)
		return;

	va_list args;
	va_start(args, format);
	vfprintf(g_log, format, args);
	va_end(args);
	fputc('\n', g_log);
	fflush(g_log);
}
