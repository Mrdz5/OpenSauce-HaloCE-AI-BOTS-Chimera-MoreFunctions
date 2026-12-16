/*
 * OpenCE bots -> OpenSauce: external Win32 master window (160a Paso 2).
 * F10 opens / brings it to the front. Independent top-level window; the
 * Halo focus subclass blocks the pause when it takes focus.
 */
#ifndef OPENCE_MASTER_WINDOW_HPP
#define OPENCE_MASTER_WINDOW_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace MasterWindow
			{
				void Initialize();
				void Dispose();
				void Tick();
				bool IsOpen();
				void Toggle();
				/* script .lua assigned to an encounter/squad in the UI */
				bool GetSquadScript(const char* encounter, const char* squad,
				                    char* out, int out_size);
				/* 160b: optional trigger volume guard for a squad assignment
				   (empty string means "always active") */
				bool GetSquadTriggerVolume(const char* encounter, const char* squad,
				                           char* out, int out_size);
				/* 160a fix: native-AI scripts folder (<exe>\bots\native_scripts) */
				const char* NativeScriptsDir();
			};
		};
	};
};

#endif /* OPENCE_MASTER_WINDOW_HPP */
