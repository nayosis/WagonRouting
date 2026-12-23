#include "WRRemoteCallObject.h"

#include "WagonRoutingModule.h"
#include "WRRuleSubsystem.h"

#include "FGPlayerController.h"
#include "FGTrain.h"
#include "FGTrainStationIdentifier.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

void UWRRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWRRemoteCallObject, mForceNetField_UWRRemoteCallObject);
}

UWRRemoteCallObject* UWRRemoteCallObject::GetLocal(const UObject* WorldContext)
{
	AFGPlayerController* Controller = Cast<AFGPlayerController>(UGameplayStatics::GetPlayerController(WorldContext, 0));
	return Controller ? Controller->GetRemoteCallObjectOfClass<UWRRemoteCallObject>() : nullptr;
}

void UWRRemoteCallObject::SendStopInfo(AFGTrain* Train, AFGTrainStationIdentifier* Station)
{
	FWRStopInfo Info;
	if (FWRStopInfo::Build(Train, Station, Info))
	{
		Client_ReceiveStopInfo(Info);
	}
}

void UWRRemoteCallObject::Server_RequestStopInfo_Implementation(AFGTrain* Train, AFGTrainStationIdentifier* Station)
{
	SendStopInfo(Train, Station);
}

void UWRRemoteCallObject::Server_SetRule_Implementation(AFGTrain* Train, AFGTrainStationIdentifier* Station, int32 Wagon, int32 Platform)
{
	AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(this);
	FWRStopInfo Info;
	if (!Rules || !FWRStopInfo::Build(Train, Station, Info))
	{
		return;
	}

	const bool bValidPlatform = Platform == FWRStopInfo::WRAuto || Platform == 0
		|| (Info.Platforms.IsValidIndex(Platform - 1) && Info.Platforms[Platform - 1] != EWRPlatformKind::Empty);
	if (Info.Wagons.IsValidIndex(Wagon - 1) && bValidPlatform)
	{
		const FString TrainName = Train->GetTrainName().ToString();
		const FString StationName = Station->GetStationName().ToString();
		FWRRoutingTable& Table = Rules->FindOrAddTable(TrainName, StationName);
		if (Platform == FWRStopInfo::WRAuto)
		{
			Table.ClearRule(Wagon);
		}
		else
		{
			Table.SetRule(Wagon, Platform);
		}
		UE_LOG(LogWagonRouting, Log, TEXT("Interface : %s"), *Table.Describe());
		if (Table.Rules.Num() == 0)
		{
			Rules->RemoveTable(TrainName, StationName); // Invalide Table.
		}
	}
	// Même après un refus : l'interface doit revenir à l'état réel.
	SendStopInfo(Train, Station);
}

void UWRRemoteCallObject::Server_ClearRules_Implementation(AFGTrain* Train, AFGTrainStationIdentifier* Station)
{
	AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(this);
	if (Rules && IsValid(Train) && IsValid(Station))
	{
		Rules->RemoveTable(Train->GetTrainName().ToString(), Station->GetStationName().ToString());
		SendStopInfo(Train, Station);
	}
}

void UWRRemoteCallObject::Client_ReceiveStopInfo_Implementation(const FWRStopInfo& Info)
{
	OnStopInfoReceived.Broadcast(Info);
}
