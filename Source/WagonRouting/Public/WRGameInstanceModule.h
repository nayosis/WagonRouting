#pragma once

#include "CoreMinimal.h"
#include "Module/GameInstanceModule.h"
#include "WRGameInstanceModule.generated.h"

/**
 * Module d'instance du mod : enregistre le lien réseau et accroche l'interface aux réglages d'arrêt du jeu.
 * SML trouve cette classe C++ tout seul : pas de Blueprint à créer.
 */
UCLASS()
class WAGONROUTING_API UWRGameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()

public:
	UWRGameInstanceModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;

private:
	void InstallStopPanel();

	UPROPERTY()
	TObjectPtr<UWidgetBlueprintHookData> StopPanelHook;
};
