#include "WagonRoutingModule.h"
#include "WRDockingHook.h"
#include "WRTransferVisuals.h"

DEFINE_LOG_CATEGORY(LogWagonRouting);

void FWagonRoutingModule::StartupModule()
{
	// Les hooks natifs ne s'installent que dans le jeu empaqueté (client ou serveur dédié), pas dans l'éditeur.
#if !WITH_EDITOR
	FWRDockingHook::Install();
	UWRTransferVisuals::InstallHooks();
#endif
}

IMPLEMENT_GAME_MODULE(FWagonRoutingModule, WagonRouting);
