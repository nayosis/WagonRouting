#include "WRTransferVisuals.h"

#include "WRHose.h"
#include "WagonRoutingModule.h"

#include "Buildables/Animation/FGAnimInstanceTrainDocking.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFreightWagon.h"
#include "FGRailroadVehicle.h"
#include "FGTrainPlatformConnection.h"
#include "GameFramework/PlayerController.h"
#include "Patching/NativeHookManager.h"

namespace
{
	constexpr float ScanInterval = 1.f;
	/** Au-delà, le tuyau n'est ni créé ni animé. */
	constexpr float ViewDistance = 25000.f;

	/** Un quai fait 16 m de long ; un peu de marge pour un train arrêté de travers. */
	constexpr double FacingAlong = 850.0;
	constexpr double FacingAside = 300.0;
	constexpr double FacingHeight = 600.0;

	bool IsTransferring(ETrainPlatformDockingStatus Status)
	{
		return Status == ETrainPlatformDockingStatus::ETPDS_Loading || Status == ETrainPlatformDockingStatus::ETPDS_Unloading;
	}

	bool IsFacing(const FWRBay& Bay, const FVector& Location, double& OutAlong)
	{
		const FVector Offset = Location - Bay.Center;
		OutAlong = FMath::Abs(Offset | Bay.Along);
		const double Aside = FMath::Abs(Offset | (FVector::UpVector ^ Bay.Along));
		return OutAlong < FacingAlong && Aside < FacingAside && FMath::Abs(Offset.Z) < FacingHeight;
	}
}

void UWRTransferVisuals::InstallHooks()
{
	// « Masquer le conteneur » devient « le laisser comme il est » : un wagon-citerne vidé garde sa citerne.
	SUBSCRIBE_METHOD(AFGFreightWagon::SetCargoMeshVisibility,
		[](TCallScope<void(*)(AFGFreightWagon*, bool)>& Scope, AFGFreightWagon* Wagon, bool bVisible)
		{
			if (bVisible || Wagon->IsDerailed())
			{
				return;
			}
			UStaticMeshComponent* Container = Wagon->mCargoMeshComponent;
			UStaticMesh* Before = Container ? Container->GetStaticMesh().Get() : nullptr;
			Scope(Wagon, true);
			if (Before && Container->GetStaticMesh() != Before)
			{
				Container->SetStaticMesh(Before);
			}
		});

	if (!IsRunningDedicatedServer())
	{
		// L'animation de la grue recopie l'état du quai avant chaque image. On lui dit que le quai est au repos :
		// la grue reste en haut, et le transfert, mené par des minuteries du serveur, n'en sait rien.
		static FAnimInstanceProxyTrainDocking Sample;
		SUBSCRIBE_METHOD_VIRTUAL_AFTER(FAnimInstanceProxyTrainDocking::PreUpdate, &Sample,
			[](FAnimInstanceProxyTrainDocking* Proxy, UAnimInstance*, float)
			{
				Proxy->DockingStatus = ETrainPlatformDockingStatus::ETPDS_None;
				Proxy->ShouldEnterTransferState = false;
				Proxy->IsFullLoad = false;
				Proxy->IsFullUnload = false;
			});
	}

	UE_LOG(LogWagonRouting, Log, TEXT("Hooks d'affichage installés"));
}

bool UWRTransferVisuals::ShouldCreateSubsystem(UObject* Outer) const
{
#if WITH_EDITOR
	return false;
#else
	return Super::ShouldCreateSubsystem(Outer);
#endif
}

bool UWRTransferVisuals::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game;
}

TStatId UWRTransferVisuals::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWRTransferVisuals, STATGROUP_Tickables);
}

void UWRTransferVisuals::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	TimeToScan -= DeltaTime;
	if (TimeToScan <= 0.f)
	{
		TimeToScan = ScanInterval;
		Scan();
	}
	if (Bays.Num() == 0)
	{
		return;
	}

	for (FWRBay& Bay : Bays)
	{
		Bay.bPlug = false;
	}

	// 1. Chaque quai qui transfère réclame le tuyau du quai en face de son wagon, qui n'est pas forcément lui.
	for (FWRBay& Bay : Bays)
	{
		const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
		if (!Platform)
		{
			continue;
		}
		AFGRailroadVehicle* Vehicle = Platform->GetDockedActor();
		const ETrainPlatformDockingStatus Status = Platform->GetDockingStatus();
		if (Vehicle != Bay.Vehicle.Get() || Status != Bay.Status)
		{
			Bay.Vehicle = Vehicle;
			Bay.Status = Status;
			Bay.Elapsed = 0.f;
		}
		if (!Vehicle)
		{
			continue;
		}
		HideCraneContainer(Platform);
		if (!IsTransferring(Status))
		{
			continue;
		}
		// Sans courant, le jeu suspend le transfert : le tuyau reste branché.
		if (Platform->HasPower())
		{
			Bay.Elapsed += DeltaTime;
		}
		// Le tuyau rentre avant la fin, sinon le train partirait avec.
		const float Duration = GetTransferTime(Platform, Status);
		if (Bay.Elapsed > FMath::Max(Duration - AWRHose::UnplugTime, Duration * 0.5f))
		{
			continue;
		}
		FWRBay* Facing = FindBayFacing(Vehicle);
		AWRHose* Hose = Facing ? Facing->Hose.Get() : nullptr;
		if (!Hose)
		{
			continue; // Wagon sans quai de fret en face : le transfert se fait sans tuyau.
		}
		if (Hose->IsAtRest())
		{
			FVector Roof;
			if (!FindRoof(Vehicle, Roof))
			{
				continue;
			}
			Hose->SetTarget(Roof);
		}
		Facing->bPlug = true;
		Facing->bToWagon = Status == ETrainPlatformDockingStatus::ETPDS_Loading;
		Facing->Plugged = Vehicle;
	}

	// 2. Les tuyaux avancent.
	for (FWRBay& Bay : Bays)
	{
		AWRHose* Hose = Bay.Hose.Get();
		if (!Hose || (!Bay.bPlug && Hose->IsAtRest()) || !IsNearCamera(Bay.Center))
		{
			continue;
		}
		const AFGRailroadVehicle* Plugged = Bay.Plugged.Get();
		double Along = 0.0;
		const bool bLeaving = !Plugged || !IsFacing(Bay, Plugged->GetActorLocation(), Along) || Plugged->GetVelocity().SizeSquared() > FMath::Square(20.0);
		Hose->Advance(DeltaTime, Bay.bPlug, Bay.bToWagon, bLeaving);
	}
}

void UWRTransferVisuals::Scan()
{
	for (TActorIterator<AFGFreightWagon> It(GetWorld()); It; ++It)
	{
		KeepContainer(*It);
	}
	if (GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		ScanBays();
	}
}

void UWRTransferVisuals::ScanBays()
{
	TSet<const AFGBuildableTrainPlatformCargo*> Known;
	for (int32 Index = Bays.Num() - 1; Index >= 0; --Index)
	{
		if (const AFGBuildableTrainPlatformCargo* Platform = Bays[Index].Platform.Get())
		{
			Known.Add(Platform);
			continue;
		}
		if (AWRHose* Hose = Bays[Index].Hose.Get())
		{
			Hose->Destroy();
		}
		Bays.RemoveAtSwap(Index);
	}

	for (TActorIterator<AFGBuildableTrainPlatformCargo> It(GetWorld()); It; ++It)
	{
		AFGBuildableTrainPlatformCargo* Platform = *It;
		if (Known.Contains(Platform))
		{
			continue;
		}
		// Les deux raccords du quai sont aux extrémités de sa voie.
		TInlineComponentArray<UFGTrainPlatformConnection*> Ends(Platform);
		if (Ends.Num() != 2)
		{
			continue;
		}
		const FVector A = Ends[0]->GetComponentLocation();
		const FVector B = Ends[1]->GetComponentLocation();
		const FVector Along = (B - A).GetSafeNormal2D();
		if (Along.IsNearlyZero())
		{
			continue;
		}
		FWRBay& Bay = Bays.AddDefaulted_GetRef();
		Bay.Platform = Platform;
		Bay.Center = (A + B) * 0.5;
		Bay.Along = Along;
	}

	for (FWRBay& Bay : Bays)
	{
		if (!Bay.Hose.IsValid() && IsNearCamera(Bay.Center))
		{
			CreateHose(Bay);
		}
	}
}

void UWRTransferVisuals::CreateHose(FWRBay& Bay) const
{
	UWorld* World = GetWorld();
	const FVector Up = FVector::UpVector;
	const FVector Side = Up ^ Bay.Along;
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FCollisionQueryParams Precise(SCENE_QUERY_STAT(WagonRoutingTank), true);

	// Le bac longe la voie d'un côté, la passerelle est plus basse de l'autre : à hauteur de conteneur,
	// la surface la plus proche est celle du bac.
	FVector Face = FVector::ZeroVector;
	FVector TowardsTrack = FVector::ZeroVector;
	for (const double Height : { 300.0, 230.0 })
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const double Sign : { -1.0, 1.0 })
		{
			const FVector Outwards = Side * Sign;
			const FVector Start = Bay.Center + Up * Height + Outwards * 120.0;
			FHitResult Hit;
			if (World->LineTraceSingleByObjectType(Hit, Start, Start + Outwards * 530.0, Solid, Precise) && !Hit.bStartPenetrating && Hit.Distance < Nearest)
			{
				Nearest = Hit.Distance;
				Face = Hit.ImpactPoint;
				TowardsTrack = -Outwards;
			}
		}
		if (!TowardsTrack.IsZero())
		{
			break;
		}
	}

	FHitResult Top;
	const FVector Inside = Face - TowardsTrack * 35.0;
	const FVector From(Inside.X, Inside.Y, Bay.Center.Z + 700.0);
	const bool bFound = !TowardsTrack.IsZero()
		&& World->LineTraceSingleByObjectType(Top, From, From - Up * 500.0, Solid, Precise)
		&& !Top.bStartPenetrating && Top.ImpactNormal.Z > 0.5;
	if (!bFound)
	{
		if (!Bay.bReportedNoTank)
		{
			Bay.bReportedNoTank = true;
			UE_LOG(LogWagonRouting, Warning, TEXT("Tuyau : bac introuvable pour %s, son tuyau ne s'affichera pas"), *GetNameSafe(Bay.Platform.Get()));
		}
		return;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWRHose* Hose = World->SpawnActor<AWRHose>(Params))
	{
		Hose->Setup(Top.ImpactPoint, TowardsTrack);
		Bay.Hose = Hose;
		UE_LOG(LogWagonRouting, Log, TEXT("Tuyau posé sur %s : bac à %.0f cm de la voie, dessus à %.0f cm"), *GetNameSafe(Bay.Platform.Get()),
			FVector::Dist2D(Face, Bay.Center), Top.ImpactPoint.Z - Bay.Center.Z);
	}
}

void UWRTransferVisuals::KeepContainer(AFGFreightWagon* Wagon)
{
	UStaticMeshComponent* Container = IsValid(Wagon) ? Wagon->mCargoMeshComponent.Get() : nullptr;
	if (!Container || Wagon->IsHidden() || Wagon->IsDerailed())
	{
		return;
	}
	if (!Container->IsVisible())
	{
		Wagon->SetCargoMeshVisibility(true);
	}
	if (!Container->GetStaticMesh())
	{
		// Wagon qui n'a encore rien transporté : le jeu ne lui a pas choisi de conteneur.
		Container->SetStaticMesh(Wagon->mContainerMeshStandard.LoadSynchronous());
	}
}

void UWRTransferVisuals::HideCraneContainer(const AFGBuildableTrainPlatformCargo* Platform)
{
	UStaticMeshComponent* Container = Platform->mCargoMeshComponent;
	if (Container && Container->IsVisible())
	{
		Container->SetVisibility(false, true);
	}
}

float UWRTransferVisuals::GetTransferTime(const AFGBuildableTrainPlatformCargo* Platform, ETrainPlatformDockingStatus Status)
{
	return Status == ETrainPlatformDockingStatus::ETPDS_Loading ? Platform->mTimeToCompleteLoad : Platform->mTimeToCompleteUnload;
}

bool UWRTransferVisuals::FindRoof(const AFGRailroadVehicle* Vehicle, FVector& OutRoof)
{
	const AFGFreightWagon* Wagon = Cast<AFGFreightWagon>(Vehicle);
	UStaticMeshComponent* Container = Wagon ? Wagon->mCargoMeshComponent.Get() : nullptr;
	if (!Container || !Container->GetStaticMesh())
	{
		return false;
	}
	const FBox Box = Container->Bounds.GetBox();
	const FVector Center = Box.GetCenter();
	OutRoof = FVector(Center.X, Center.Y, Box.Max.Z);
	// La boîte englobante compte aussi ce qui dépasse du toit : on cherche la vraie surface au milieu.
	FHitResult Hit;
	const FCollisionQueryParams Precise(SCENE_QUERY_STAT(WagonRoutingRoof), true);
	if (Container->LineTraceComponent(Hit, OutRoof + FVector::UpVector * 50.0, Center, Precise))
	{
		OutRoof = Hit.ImpactPoint;
	}
	return true;
}

FWRBay* UWRTransferVisuals::FindBayFacing(const AFGRailroadVehicle* Vehicle)
{
	FWRBay* Best = nullptr;
	double BestAlong = TNumericLimits<double>::Max();
	const FVector Location = Vehicle->GetActorLocation();
	for (FWRBay& Bay : Bays)
	{
		double Along = 0.0;
		if (IsFacing(Bay, Location, Along) && Along < BestAlong)
		{
			BestAlong = Along;
			Best = &Bay;
		}
	}
	return Best;
}

bool UWRTransferVisuals::IsNearCamera(const FVector& Location) const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	return Player && Player->PlayerCameraManager
		&& FVector::DistSquared(Player->PlayerCameraManager->GetCameraLocation(), Location) < FMath::Square(ViewDistance);
}
