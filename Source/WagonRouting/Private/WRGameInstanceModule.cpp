#include "WRGameInstanceModule.h"

#include "UI/WRStopPanel.h"
#include "WagonRoutingModule.h"
#include "WRRemoteCallObject.h"

#include "Engine/Engine.h"
#include "Patching/WidgetBlueprintHookManager.h"

UWRGameInstanceModule::UWRGameInstanceModule()
{
	bRootModule = true;
	RemoteCallObjects.Add(UWRRemoteCallObject::StaticClass());
}

void UWRGameInstanceModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);
#if !WITH_EDITOR
	if (Phase == ELifecyclePhase::POST_INITIALIZATION && !IsRunningDedicatedServer())
	{
		InstallStopPanel();
	}
#endif
}

void UWRGameInstanceModule::InstallStopPanel()
{
	UWidgetBlueprintHookManager* Manager = GEngine ? GEngine->GetEngineSubsystem<UWidgetBlueprintHookManager>() : nullptr;
	if (!Manager || StopPanelHook)
	{
		return;
	}

	// Fenêtre « réglages de l'arrêt » de l'horaire ; VerticalBox_58 contient la condition d'attente et les filtres.
	UWidgetBlueprintHookData* Hook = NewObject<UWidgetBlueprintHookData>(this);
	Hook->WidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(TEXT(
		"/Game/FactoryGame/Buildable/Vehicle/Train/Locomotive/UI/TimeTable/BPW_Train_TimeTable_StationSettings.BPW_Train_TimeTable_StationSettings_C")));
	Hook->ParentWidgetName = TEXT("VerticalBox_58");
	Hook->NewWidgetClass = UWRStopPanel::StaticClass();
	Hook->NewWidgetName = TEXT("WagonRouting_StopPanel");
	// Pas de SlotConfiguration : SML 3.12.1 déréférence un pointeur nul quand le parent est une VerticalBox.

	// Une mise à jour du jeu peut renommer ces éléments : on le dit dans le journal au lieu de planter.
	if (!Hook->WidgetClass.LoadSynchronous() || !Hook->ResolveParentWidgetOnArchetype())
	{
		UE_LOG(LogWagonRouting, Error, TEXT("Interface non installée : la fenêtre des réglages d'arrêt a changé dans le jeu. /wr reste utilisable."));
		return;
	}
	Manager->RegisterWidgetBlueprintHook(Hook);
	StopPanelHook = Hook;
	UE_LOG(LogWagonRouting, Log, TEXT("Interface installée dans les réglages d'arrêt"));
}
