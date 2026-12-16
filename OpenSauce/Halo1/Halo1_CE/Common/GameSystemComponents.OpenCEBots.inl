/*
 * Yelo: Open Sauce SDK
 *		Halo 1 (CE) Edition

 *	See license\OpenSauce\Halo1_CE for specific license information
 *
 * The OpenCE bots module. It is registered here, and nowhere else, so that
 * the feature is a single, reversible addition: remove the include of this
 * file from Common/GameSystemComponent.Definitions.inl and the bots are gone
 * from the game again.
 */
#include "Common/GameSystemComponent.IterationRoundBegin.inl"

#if		BOOST_PP_ITERATION() == 1
	#if		__GS_COMPONENT == __GS_COMPONENT_LIFECYCLE
		#define __GS_COMPONENT_INITIALIZE	OpenCE::Bots::Initialize
		#define __GS_COMPONENT_DISPOSE		OpenCE::Bots::Dispose
		#define __GS_COMPONENT_UPDATE		OpenCE::Bots::Update
	#elif	__GS_COMPONENT == __GS_COMPONENT_MAP_LIFECYCLE
		#define __GS_COMPONENT_INITIALIZE_FOR_NEW_MAP	OpenCE::Bots::InitializeForNewMap
		#define __GS_COMPONENT_DISPOSE_FROM_OLD_MAP		OpenCE::Bots::DisposeFromOldMap
	#endif
#endif

#include "Common/GameSystemComponent.IterationRoundEnd.inl"
