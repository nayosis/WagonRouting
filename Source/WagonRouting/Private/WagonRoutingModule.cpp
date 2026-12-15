#include "WagonRoutingModule.h"
#include "WRDockingHook.h"

DEFINE_LOG_CATEGORY(LogWagonRouting);

void FWagonRoutingModule::StartupModule()
{
	// Les hooks natifs ne s'installent que dans le jeu empaqueté (client ou serveur dédié), pas dans l'éditeur.
#if !WITH_EDITOR
	FWRDockingHook::Install();
#endif
}

IMPLEMENT_GAME_MODULE(FWagonRoutingModule, WagonRouting);
