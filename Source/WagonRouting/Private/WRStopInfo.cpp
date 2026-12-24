#include "WRStopInfo.h"

#include "WRDockingHook.h"
#include "WRRuleSubsystem.h"

#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGLocomotive.h"
#include "FGRailroadVehicle.h"
#include "FGTrain.h"
#include "FGTrainStationIdentifier.h"
#include "Resources/FGItemDescriptor.h"

namespace
{
	void ReadContents(const AFGFreightWagon* Wagon, FWRWagonInfo& Info)
	{
		const UFGInventoryComponent* Inventory = Wagon->GetFreightInventory();
		if (!Inventory)
		{
			return;
		}
		TArray<FInventoryStack> Stacks;
		Inventory->GetInventoryStacks(Stacks);
		TMap<TSubclassOf<UFGItemDescriptor>, int32> Totals;
		for (const FInventoryStack& Stack : Stacks)
		{
			if (Stack.HasItems())
			{
				Totals.FindOrAdd(Stack.Item.GetItemClass()) += Stack.NumItems;
			}
		}
		for (const TPair<TSubclassOf<UFGItemDescriptor>, int32>& Total : Totals)
		{
			if (Total.Value > Info.Amount)
			{
				Info.Item = Total.Key;
				Info.Amount = Total.Value;
			}
		}
		Info.bMixed = Totals.Num() > 1;
	}
}

bool FWRStopInfo::Build(AFGTrain* InTrain, AFGTrainStationIdentifier* InStation, FWRStopInfo& OutInfo)
{
	OutInfo = FWRStopInfo();
	OutInfo.Train = InTrain;
	OutInfo.Station = InStation;

	AFGBuildableRailroadStation* Building = IsValid(InStation) ? InStation->GetStation() : nullptr;
	if (!IsValid(InTrain) || !Building)
	{
		return false;
	}

	TArray<AFGBuildableTrainPlatform*> Buildings;
	FWRDockingHook::CollectPlatforms(Building, Buildings);
	for (AFGBuildableTrainPlatform* Platform : Buildings)
	{
		const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Platform);
		OutInfo.Platforms.Add(!Cargo ? EWRPlatformKind::Empty : Cargo->GetIsInLoadMode() ? EWRPlatformKind::Load : EWRPlatformKind::Unload);
	}

	const AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(Building);
	const FWRRoutingTable* Table = Rules ? Rules->FindTable(InTrain->GetTrainName().ToString(), InStation->GetStationName().ToString()) : nullptr;

	TArray<AFGRailroadVehicle*> Vehicles;
	FWRDockingHook::CollectVehiclesAwayFromStation(InTrain, Vehicles);
	for (int32 Segment = 1; Segment < Vehicles.Num(); ++Segment)
	{
		const AFGFreightWagon* Wagon = Cast<AFGFreightWagon>(Vehicles[Segment]);
		if (!Wagon)
		{
			continue; // Même numérotation qu'à l'accostage : les locomotives ne comptent pas.
		}
		FWRWagonInfo& Info = OutInfo.Wagons.AddDefaulted_GetRef();
		ReadContents(Wagon, Info);
		for (int32 Index = 0; Index < Buildings.Num(); ++Index)
		{
			if (OutInfo.Platforms[Index] != EWRPlatformKind::Empty && !FWRDockingHook::CanServe(Wagon, Buildings[Index]))
			{
				Info.BlockedPlatforms.Add(Index + 1);
			}
		}
		if (OutInfo.Platforms.IsValidIndex(Segment - 1) && OutInfo.Platforms[Segment - 1] != EWRPlatformKind::Empty && !Info.BlockedPlatforms.Contains(Segment))
		{
			Info.AutoPlatform = Segment;
		}
		int32 Platform = 0;
		Info.Rule = Table && Table->FindRule(OutInfo.Wagons.Num(), Platform) ? Platform : WRAuto;
	}
	return true;
}
