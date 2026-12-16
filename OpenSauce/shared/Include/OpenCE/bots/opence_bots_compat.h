/*
 * OpenCE bots -> MSVC 2013 compatibility header.
 *
 * Force-included (via /FI) for the vendored OpenCE bot sources only.
 * It never touches the engine: it only supplies the platform bits that the
 * OpenCE sources assume and that MSVC 2013 / x86 does not provide:
 *
 *  - the network/session capacity constants (HALO_PORT_*), which upstream
 *    OpenCE takes from port/linux/include/halo_port_capacity.h.
 *  - a C99 snprintf: MSVC 2013 declares no `snprintf` in C mode, so the
 *    call in bots.c would be an implicit declaration and, with the project
 *    built as /Gz (stdcall by default), it would be emitted as the
 *    non-existent `_snprintf@24` instead of the CRT's cdecl `_snprintf`.
 *    The wrapper below keeps C99 semantics (always null terminated, the
 *    return value is the length that would have been written), which is
 *    what the OpenCE sources expect.
 */

#ifndef OPENCE_BOTS_COMPAT_H
#define OPENCE_BOTS_COMPAT_H

#include "../port/linux/include/halo_port_capacity.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

/*
 * MSVC has no __builtin_rint. OpenCE's cseries.h uses it in fast_ftol();
 * without this, C mode takes an implicit declaration (and C++ mode does not
 * compile at all).
 */
#if defined(_MSC_VER) && !defined(__GNUC__)
#undef __builtin_rint
#define __builtin_rint(value) rint(value)
#endif

#if defined(_MSC_VER) && !defined(__cplusplus)

static int opence_bots_snprintf(char *buffer, size_t count, const char *format, ...)
{
	int result;
	va_list arguments;

	va_start(arguments, format);
	result = vsnprintf(buffer, count, format, arguments);
	va_end(arguments);

	/* MSVC's vsnprintf does not terminate a truncated string */
	if (count > 0 && (result < 0 || (size_t)result >= count))
		buffer[count - 1] = '\0';

	return result;
}

#undef snprintf
#define snprintf opence_bots_snprintf

#endif /* _MSC_VER && !__cplusplus */

#endif /* OPENCE_BOTS_COMPAT_H */
