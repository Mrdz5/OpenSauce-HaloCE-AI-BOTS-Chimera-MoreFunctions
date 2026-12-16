/*
 * OpenCE bots -> OpenSauce: donor map reader (TAG_PACK_INJECTION_PLAN.md, T0/T1).
 *
 * T0/T1 are READ ONLY. This unit parses the map files dropped in
 * <exe dir>\bots\donor_maps\*.map / *.yelo, enumerates their bipd and weap
 * tags and walks their tag references, then writes a summary to
 * opence_boot.log. It never writes a tag, a tag instance or the active map.
 */
#ifndef OPENCE_BOTS_DONOR_HPP
#define OPENCE_BOTS_DONOR_HPP

namespace Yelo
{
	namespace OpenCE
	{
		namespace Bots
		{
			namespace Donor
			{
				/* a root the plan's later phases will be able to inject */
				struct s_root
				{
					char group[5];     /* "bipd" or "weap" */
					char path[128];
					long handle;       /* the donor datum handle */
					long dependency_count;
					long file_index;   /* index into the scanned donor files */
					long instance_index;
				};

				/* called once from the module's Initialize(): creates
				   <exe dir>\bots\donor_maps\ and writes the folder line */
				void API_FUNC Initialize();

				/* §122 phase 1: reads bots\donor_maps\*.yelo into memory at
				   startup/ui.map without touching the active tag table. */
				void API_FUNC PreloadDonorCache();

				/* T0/T1: scans and logs the donors. Read only. */
				void API_FUNC ScanOnMapLoad();

				/* T2/T3: inject the roots and their dependencies into the
				   enlarged tag heap. Call ONLY in a local game (the module
				   checks IsCampaignMap()/no remote clients first). */
				void API_FUNC InjectOnMapLoad();

				/* frees the VirtualAlloc pool used by T3 external resources */
				void API_FUNC DisposeExternalPool();

				/* counts/roots from the last successful scan */
				long API_FUNC BipedCount();
				long API_FUNC WeaponCount();
				long API_FUNC RootCount();
				const s_root* API_FUNC Root(long index);
				long API_FUNC DependencyCount(long root);
				long API_FUNC Dependency(long root, long index); /* donor instance index */

				/* the registered, injected tags (full datum handles) */
				long API_FUNC InjectedBipedCount();
				long API_FUNC InjectedWeaponCount();
				long API_FUNC InjectedBiped(long index);
				long API_FUNC InjectedWeapon(long index);
			};
		};
	};
};

#endif
