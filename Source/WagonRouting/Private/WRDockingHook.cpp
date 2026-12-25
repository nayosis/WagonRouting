#include "WRDockingHook.h"

#include "WagonRoutingModule.h"
#include "WRRuleSubsystem.h"

#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "FGFreightWagon.h"
#include "FGLocomotive.h"
#include "FGRailroadVehicle.h"
#include "FGTrain.h"
#include "FGTrainPlatformConnection.h"
#include "FGTrainStationIdentifier.h"
#include "Patching/NativeHookManager.h"
#include "TimerManager.h"

namespace
{
	/** Pause entre deux wagons servis par le même quai, en secondes : l'état « au repos » a le temps d'arriver chez les joueurs. */
	constexpr float NextWagonDelay = 1.5f;
	constexpr float NextWagonRetry = 0.25f;
	/** Au-delà, on accoste quand même plutôt que de bloquer le train. */
	constexpr float NextWagonMaxWait = 5.f;
}

void FWRDockingHook::Install()
{
	SUBSCRIBE_METHOD(AFGBuildableRailroadStation::DockVehiclesToPlatforms,
		[](TCallScope<bool(*)(AFGBuildableRailroadStation*, AFGLocomotive*)>& Scope, AFGBuildableRailroadStation* Station, AFGLocomotive* Locomotive)
		{
			bool Result = false;
			if (TryDockWithTable(Station, Locomotive, Result))
			{
				Scope.Override(Result);
			}
		});

	SUBSCRIBE_METHOD(AFGBuildableRailroadStation::NotifyPlatformDockingComplete,
		[](TCallScope<void(*)(AFGBuildableRailroadStation*, AFGBuildableTrainPlatform*)>& Scope, AFGBuildableRailroadStation* Station, AFGBuildableTrainPlatform* Platform)
		{
			if (HandlePlatformComplete(Station, Platform))
			{
				Scope.Cancel();
			}
		});

	UE_LOG(LogWagonRouting, Log, TEXT("Hooks d'accostage installés"));
}

FString FWRDockingHook::GetTrainName(const AFGLocomotive* Locomotive)
{
	const AFGTrain* Train = Locomotive ? Locomotive->GetTrain() : nullptr;
	return Train ? Train->GetTrainName().ToString() : FString();
}

FString FWRDockingHook::GetStationName(const AFGBuildableRailroadStation* Station)
{
	const AFGTrainStationIdentifier* Identifier = Station ? Station->GetStationIdentifier() : nullptr;
	return Identifier ? Identifier->GetStationName().ToString() : FString();
}

bool FWRDockingHook::CanServe(const AFGFreightWagon* Wagon, const AFGBuildableTrainPlatform* Platform)
{
	const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Platform);
	return Wagon && Cargo && Wagon->CanDockWithPlatformOfType(Cargo->mFreightCargoType);
}

void FWRDockingHook::CollectPlatforms(AFGBuildableRailroadStation* Station, TArray<AFGBuildableTrainPlatform*>& OutPlatforms)
{
	OutPlatforms.Reset();
	TSet<AFGBuildableTrainPlatform*> Seen;
	Seen.Add(Station);

	UFGTrainPlatformConnection* Connection = Station->GetStationOutputConnection();
	while (Connection)
	{
		UFGTrainPlatformConnection* Other = Connection->GetConnectedTo();
		AFGBuildableTrainPlatform* Platform = Other ? Other->GetPlatformOwner() : nullptr;
		// On s'arrête au bout de la rangée, ou sur une autre gare collée à celle-ci.
		if (!Platform || Seen.Contains(Platform) || Platform->IsA<AFGBuildableRailroadStation>())
		{
			break;
		}
		Seen.Add(Platform);
		OutPlatforms.Add(Platform);
		Connection = Platform->GetConnectionInOppositeDirection(Other);
	}
}

void FWRDockingHook::CollectVehicles(AFGLocomotive* Locomotive, const TArray<AFGBuildableTrainPlatform*>& Platforms, TArray<AFGRailroadVehicle*>& OutVehicles)
{
	OutVehicles.Reset();
	OutVehicles.Add(Locomotive);

	AFGRailroadVehicle* Front = Locomotive->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_FRONT);
	AFGRailroadVehicle* Back = Locomotive->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_BACK);

	// Le premier véhicule est celui qui est du côté des quais.
	AFGRailroadVehicle* Next = Front ? Front : Back;
	if (Front && Back && Platforms.Num() > 0)
	{
		const FVector FirstPlatform = Platforms[0]->GetActorLocation();
		Next = FVector::DistSquared(Front->GetActorLocation(), FirstPlatform) <= FVector::DistSquared(Back->GetActorLocation(), FirstPlatform) ? Front : Back;
	}

	WalkFrom(Locomotive, Next, OutVehicles);
}

void FWRDockingHook::WalkFrom(AFGRailroadVehicle* Start, AFGRailroadVehicle* Next, TArray<AFGRailroadVehicle*>& OutVehicles)
{
	AFGRailroadVehicle* Previous = Start;
	AFGRailroadVehicle* Current = Next;
	while (Current && !OutVehicles.Contains(Current))
	{
		OutVehicles.Add(Current);
		AFGRailroadVehicle* A = Current->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_FRONT);
		AFGRailroadVehicle* B = Current->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_BACK);
		AFGRailroadVehicle* Following = (A != Previous) ? A : B;
		Previous = Current;
		Current = Following;
	}
}

void FWRDockingHook::CollectVehiclesAwayFromStation(const AFGTrain* Train, TArray<AFGRailroadVehicle*>& OutVehicles)
{
	OutVehicles.Reset();
	AFGRailroadVehicle* Head = Train->GetMultipleUnitMaster();
	if (!Head)
	{
		// Personne aux commandes : la première locomotive de la rame.
		TArray<AFGRailroadVehicle*> All;
		if (AFGRailroadVehicle* First = Train->GetFirstVehicle())
		{
			All.Add(First);
			AFGRailroadVehicle* Front = First->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_FRONT);
			WalkFrom(First, Front ? Front : First->GetCoupledVehicleAt(ERailroadVehicleCoupler::RVC_BACK), All);
		}
		AFGRailroadVehicle** Found = All.FindByPredicate([](const AFGRailroadVehicle* Vehicle) { return Vehicle->IsA<AFGLocomotive>(); });
		Head = Found ? *Found : nullptr;
	}
	if (!Head)
	{
		return;
	}

	// Locomotives en double traction : on garde le côté où se trouvent les wagons.
	int32 BestWagons = -1;
	for (const ERailroadVehicleCoupler Side : { ERailroadVehicleCoupler::RVC_FRONT, ERailroadVehicleCoupler::RVC_BACK })
	{
		TArray<AFGRailroadVehicle*> Vehicles;
		Vehicles.Add(Head);
		WalkFrom(Head, Head->GetCoupledVehicleAt(Side), Vehicles);
		int32 Wagons = 0;
		for (const AFGRailroadVehicle* Vehicle : Vehicles)
		{
			Wagons += Vehicle->IsA<AFGFreightWagon>() ? 1 : 0;
		}
		if (Wagons > BestWagons)
		{
			BestWagons = Wagons;
			OutVehicles = MoveTemp(Vehicles);
		}
	}
}

bool FWRDockingHook::TryDockWithTable(AFGBuildableRailroadStation* Station, AFGLocomotive* Locomotive, bool& OutResult)
{
	if (!Station || !Locomotive || !Station->HasAuthority())
	{
		return false;
	}

	AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(Station);
	if (!Rules)
	{
		return false;
	}
	Rules->ActivePlans.Remove(Station);

	const FString TrainName = GetTrainName(Locomotive);
	const FString StationName = GetStationName(Station);
	const FWRRoutingTable* Table = Rules->FindTable(TrainName, StationName);
	if (!Table || Table->Rules.Num() == 0)
	{
		return false; // Pas de table : le jeu garde son comportement.
	}

	TArray<AFGBuildableTrainPlatform*> Platforms;
	CollectPlatforms(Station, Platforms);
	TArray<AFGRailroadVehicle*> Vehicles;
	CollectVehicles(Locomotive, Platforms, Vehicles);

	UE_LOG(LogWagonRouting, Log, TEXT("Accostage de '%s' à '%s' : %d quai(s), %d véhicule(s) côté quais"),
		*TrainName, *StationName, Platforms.Num(), Vehicles.Num() - 1);

	// Plan : pour chaque quai, la liste ordonnée des wagons à servir.
	TArray<TArray<AFGRailroadVehicle*>> Queues;
	Queues.SetNum(Platforms.Num());

	int32 WagonNumber = 0;
	for (int32 Segment = 1; Segment < Vehicles.Num(); ++Segment)
	{
		AFGFreightWagon* Wagon = Cast<AFGFreightWagon>(Vehicles[Segment]);
		if (!Wagon)
		{
			continue; // Les locomotives ne sont pas numérotées.
		}
		++WagonNumber;

		int32 Target = 0;
		const bool bHasRule = Table->FindRule(WagonNumber, Target);
		if (!bHasRule)
		{
			Target = Segment; // Auto : le quai qui est en face.
		}

		if (Target == 0)
		{
			UE_LOG(LogWagonRouting, Log, TEXT("  wagon %d : ignoré"), WagonNumber);
			continue;
		}
		if (!Platforms.IsValidIndex(Target - 1))
		{
			if (bHasRule)
			{
				UE_LOG(LogWagonRouting, Warning, TEXT("  wagon %d : le quai %d n'existe pas dans cette gare"), WagonNumber, Target);
			}
			continue;
		}
		if (!Platforms[Target - 1]->IsA<AFGBuildableTrainPlatformCargo>())
		{
			if (bHasRule)
			{
				UE_LOG(LogWagonRouting, Warning, TEXT("  wagon %d : le quai %d n'est pas un quai de fret"), WagonNumber, Target);
			}
			continue;
		}
		if (!CanServe(Wagon, Platforms[Target - 1]))
		{
			UE_LOG(LogWagonRouting, Warning, TEXT("  wagon %d : ignoré, son contenu (solide ou fluide) ne va pas avec le quai %d"), WagonNumber, Target);
			continue;
		}

		Queues[Target - 1].Add(Wagon);
		UE_LOG(LogWagonRouting, Log, TEXT("  wagon %d (segment %d) -> quai %d%s"), WagonNumber, Segment, Target, bHasRule ? TEXT("") : TEXT(" (auto)"));
	}

	// La gare ne libère le train que quand tous les quais de cette liste ont fini :
	// on n'y met que les quais qui ont au moins un wagon.
	Station->mDockedPlatformList.Reset();
	FWRDockingPlan& Plan = Rules->ActivePlans.Add(Station);
	Plan.Locomotive = Locomotive;
	for (int32 Index = 0; Index < Platforms.Num(); ++Index)
	{
		if (Queues[Index].Num() == 0)
		{
			continue;
		}
		Station->mDockedPlatformList.Add(Platforms[Index]);
		TArray<TWeakObjectPtr<AFGRailroadVehicle>>& Pending = Plan.Pending.Add(Platforms[Index]);
		for (int32 Q = 1; Q < Queues[Index].Num(); ++Q)
		{
			Pending.Add(Queues[Index][Q]);
		}
	}

	if (Station->mDockedPlatformList.Num() == 0)
	{
		UE_LOG(LogWagonRouting, Log, TEXT("  aucun wagon à servir"));
		Rules->ActivePlans.Remove(Station);
		OutResult = false;
		return true;
	}

	// Liste complète avant de prévenir les quais : un quai sans rien à transférer peut finir tout de suite.
	const TArray<TObjectPtr<AFGBuildableTrainPlatform>> Docked = Station->mDockedPlatformList;
	for (AFGBuildableTrainPlatform* Platform : Docked)
	{
		const int32 Index = Platforms.IndexOfByKey(Platform);
		Platform->NotifyTrainDocked(Queues[Index][0], Station);
	}

	OutResult = true;
	return true;
}

bool FWRDockingHook::HandlePlatformComplete(AFGBuildableRailroadStation* Station, AFGBuildableTrainPlatform* Platform)
{
	AWRRuleSubsystem* Rules = Station ? AWRRuleSubsystem::Get(Station) : nullptr;
	FWRDockingPlan* Plan = Rules ? Rules->ActivePlans.Find(Station) : nullptr;
	if (!Plan)
	{
		return false;
	}

	AFGLocomotive* Locomotive = Plan->Locomotive.Get();
	AFGTrain* Train = Locomotive ? Locomotive->GetTrain() : nullptr;
	if (!Train || Train->IsDockingCancelRequested())
	{
		// Annulation par le joueur : on laisse la gare terminer normalement.
		Rules->ActivePlans.Remove(Station);
		return false;
	}

	TArray<TWeakObjectPtr<AFGRailroadVehicle>>* Pending = Plan->Pending.Find(Platform);
	AFGRailroadVehicle* Next = nullptr;
	while (Pending && Pending->Num() > 0 && !Next)
	{
		Next = (*Pending)[0].Get();
		Pending->RemoveAt(0);
	}
	if (!Next)
	{
		return false;
	}

	UE_LOG(LogWagonRouting, Log, TEXT("Quai %s : wagon suivant %s"), *GetNameSafe(Platform), *GetNameSafe(Next));

	// Pas tout de suite : le jeu finit de ranger le transfert précédent après avoir prévenu la gare.
	ScheduleNext(Station, Platform, Next, 0.f);
	return true;
}

void FWRDockingHook::ScheduleNext(TWeakObjectPtr<AFGBuildableRailroadStation> Station, TWeakObjectPtr<AFGBuildableTrainPlatform> Platform,
	TWeakObjectPtr<AFGRailroadVehicle> Next, float Waited)
{
	if (!Station.IsValid())
	{
		return;
	}
	const float Delay = Waited > 0.f ? NextWagonRetry : NextWagonDelay;
	FTimerHandle Handle;
	Station->GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Station, Platform, Next, Waited, Delay]()
	{
		DockNext(Station, Platform, Next, Waited + Delay);
	}), Delay, false);
}

void FWRDockingHook::DockNext(TWeakObjectPtr<AFGBuildableRailroadStation> WeakStation, TWeakObjectPtr<AFGBuildableTrainPlatform> WeakPlatform,
	TWeakObjectPtr<AFGRailroadVehicle> WeakNext, float Waited)
{
	AFGBuildableRailroadStation* Station = WeakStation.Get();
	AFGBuildableTrainPlatform* Platform = WeakPlatform.Get();
	AFGRailroadVehicle* Next = WeakNext.Get();
	if (!Station || !Platform)
	{
		return;
	}

	AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(Station);
	const FWRDockingPlan* Plan = Rules ? Rules->ActivePlans.Find(Station) : nullptr;
	const AFGLocomotive* Locomotive = Plan ? Plan->Locomotive.Get() : nullptr;
	const AFGTrain* Train = Locomotive ? Locomotive->GetTrain() : nullptr;
	if (!Next || !Train || Train->IsDockingCancelRequested())
	{
		// Wagon disparu ou arrêt annulé pendant l'attente : on rend la main à la gare pour ne pas bloquer le train.
		if (Station->mDockedPlatformList.Contains(Platform))
		{
			Station->NotifyPlatformDockingComplete(Platform);
		}
		return;
	}

	const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Platform);
	if (Cargo && Cargo->mShouldExecuteLoadOrUnload && Waited < NextWagonMaxWait)
	{
		ScheduleNext(WeakStation, WeakPlatform, WeakNext, Waited);
		return;
	}
	UE_LOG(LogWagonRouting, Log, TEXT("Quai %s : accostage de %s après %.1f s (transfert en attente %d, en cours %d, vidage complet %d)"),
		*GetNameSafe(Platform), *GetNameSafe(Next), Waited, Cargo ? int32(Cargo->mShouldExecuteLoadOrUnload) : -1,
		Cargo ? int32(Cargo->mIsLoadUnloading) : -1, Cargo ? int32(Cargo->mIsFullUnload) : -1);
	Platform->NotifyTrainDocked(Next, Station);
}
