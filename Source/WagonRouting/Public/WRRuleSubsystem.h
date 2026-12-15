#pragma once

#include "CoreMinimal.h"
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
 * Prototype : uniquement côté serveur, pas encore sauvegardé ni répliqué.
 */
UCLASS()
class WAGONROUTING_API AWRRuleSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	AWRRuleSubsystem();

	static AWRRuleSubsystem* Get(const UObject* WorldContext);

	const FWRRoutingTable* FindTable(const FString& TrainName, const FString& StationName) const;
	FWRRoutingTable& FindOrAddTable(const FString& TrainName, const FString& StationName);
	bool RemoveTable(const FString& TrainName, const FString& StationName);
	const TArray<FWRRoutingTable>& GetTables() const { return Tables; }

	/** Accostages pilotés par le mod, par gare. */
	TMap<TWeakObjectPtr<AFGBuildableRailroadStation>, FWRDockingPlan> ActivePlans;

private:
	UPROPERTY()
	TArray<FWRRoutingTable> Tables;
};
