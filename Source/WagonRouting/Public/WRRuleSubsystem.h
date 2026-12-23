#pragma once

#include "CoreMinimal.h"
#include "FGSaveInterface.h"
#include "Subsystem/ModSubsystem.h"
#include "WRTypes.h"
#include "WRRuleSubsystem.generated.h"

class AFGBuildableRailroadStation;
class AFGBuildableTrainPlatform;
class AFGLocomotive;
class AFGRailroadVehicle;

/** Accostage en cours dans une gare : ce qui reste à servir sur chaque quai. Non sauvegardé. */
struct FWRDockingPlan
{
	TWeakObjectPtr<AFGLocomotive> Locomotive;

	/** Pour chaque quai, les wagons qui attendent encore leur tour (le wagon en cours n'y est plus). */
	TMap<TWeakObjectPtr<AFGBuildableTrainPlatform>, TArray<TWeakObjectPtr<AFGRailroadVehicle>>> Pending;
};

/**
 * Stocke les tables de routage (train, gare) et l'état des accostages en cours.
 * Uniquement côté serveur, non répliqué. Les tables sont enregistrées avec la partie ; les accostages en cours ne le sont pas.
 */
UCLASS()
class WAGONROUTING_API AWRRuleSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	AWRRuleSubsystem();

	// Begin IFGSaveInterface
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	virtual bool ShouldSave_Implementation() const override { return true; }
	// End IFGSaveInterface

	static AWRRuleSubsystem* Get(const UObject* WorldContext);

	const FWRRoutingTable* FindTable(const FString& TrainName, const FString& StationName) const;
	FWRRoutingTable& FindOrAddTable(const FString& TrainName, const FString& StationName);
	bool RemoveTable(const FString& TrainName, const FString& StationName);
	const TArray<FWRRoutingTable>& GetTables() const { return Tables; }

	/** Accostages pilotés par le mod, par gare. */
	TMap<TWeakObjectPtr<AFGBuildableRailroadStation>, FWRDockingPlan> ActivePlans;

private:
	UPROPERTY(SaveGame)
	TArray<FWRRoutingTable> Tables;
};
