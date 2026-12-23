#include "WRRuleSubsystem.h"

#include "WagonRoutingModule.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Subsystem/SubsystemActorManager.h"

AWRRuleSubsystem::AWRRuleSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer;
}

void AWRRuleSubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// Une table sans règle équivaut à pas de table : inutile de la garder dans la partie.
	Tables.RemoveAll([](const FWRRoutingTable& Table) { return Table.Rules.Num() == 0; });
	UE_LOG(LogWagonRouting, Log, TEXT("Sauvegarde : %d table(s) de routage"), Tables.Num());
}

void AWRRuleSubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	UE_LOG(LogWagonRouting, Log, TEXT("Chargement : %d table(s) de routage"), Tables.Num());
	for (const FWRRoutingTable& Table : Tables)
	{
		UE_LOG(LogWagonRouting, Log, TEXT("  %s"), *Table.Describe());
	}
}

AWRRuleSubsystem* AWRRuleSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}
	USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>();
	return Manager ? Manager->GetSubsystemActor<AWRRuleSubsystem>() : nullptr;
}

const FWRRoutingTable* AWRRuleSubsystem::FindTable(const FString& TrainName, const FString& StationName) const
{
	return Tables.FindByPredicate([&](const FWRRoutingTable& Table) { return Table.Matches(TrainName, StationName); });
}

FWRRoutingTable& AWRRuleSubsystem::FindOrAddTable(const FString& TrainName, const FString& StationName)
{
	if (FWRRoutingTable* Existing = Tables.FindByPredicate([&](const FWRRoutingTable& Table) { return Table.Matches(TrainName, StationName); }))
	{
		return *Existing;
	}
	FWRRoutingTable& Table = Tables.AddDefaulted_GetRef();
	Table.TrainName = TrainName;
	Table.StationName = StationName;
	return Table;
}

bool AWRRuleSubsystem::RemoveTable(const FString& TrainName, const FString& StationName)
{
	return Tables.RemoveAll([&](const FWRRoutingTable& Table) { return Table.Matches(TrainName, StationName); }) > 0;
}
