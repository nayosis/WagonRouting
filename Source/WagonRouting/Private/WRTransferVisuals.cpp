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

	/** Relevé du quai vu de dessus, en cm dans son repère. On part à côté de la grue, qui pend au-dessus de la voie. */
	constexpr double ProfileStart = 350.0;
	constexpr double ProfileEnd = 1600.0;
	constexpr double ProfileStep = 50.0;
	constexpr double ProfileTop = 1000.0;
	/** Le trottoir est plus bas que ça, le bac plus haut. */
	constexpr double TankMinHeight = 300.0;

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
		Bay.bPlugOther = false;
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
		// La forme suit ce qui est transféré, pas le quai devant lequel le wagon s'est arrêté.
		const bool bOther = Facing && Facing->Hose.IsValid() && Facing->bFluid != Bay.bFluid;
		if (bOther && !Facing->OtherHose.IsValid())
		{
			Facing->OtherHose = SpawnHose(*Facing, Bay.bFluid);
		}
		AWRHose* Hose = !Facing ? nullptr : bOther ? Facing->OtherHose.Get() : Facing->Hose.Get();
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
		(bOther ? Facing->bPlugOther : Facing->bPlug) = true;
		Facing->bToWagon = Status == ETrainPlatformDockingStatus::ETPDS_Loading;
		Facing->Plugged = Vehicle;
	}

	// 2. Les tuyaux avancent.
	for (FWRBay& Bay : Bays)
	{
		AWRHose* Hose = Bay.Hose.Get();
		AWRHose* Other = Bay.OtherHose.Get();
		const bool bIdle = !Bay.bPlug && !Bay.bPlugOther && Hose && Hose->IsAtRest() && (!Other || (Other->IsAtRest() && Other->IsHidden()));
		if (!Hose || bIdle || !IsNearCamera(Bay.Center))
		{
			continue;
		}
		const AFGRailroadVehicle* Plugged = Bay.Plugged.Get();
		double Along = 0.0;
		const bool bLeaving = !Plugged || !IsFacing(Bay, Plugged->GetActorLocation(), Along) || Plugged->GetVelocity().SizeSquared() > FMath::Square(20.0);
		Hose->Advance(DeltaTime, Bay.bPlug, Bay.bToWagon, bLeaving);
		if (Other)
		{
			Other->Advance(DeltaTime, Bay.bPlugOther, Bay.bToWagon, bLeaving);
			const bool bOtherInUse = !Other->IsAtRest();
			Other->SetActorHiddenInGame(!bOtherInUse);
			Hose->SetActorHiddenInGame(bOtherInUse);
		}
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
		for (const TWeakObjectPtr<AWRHose>& Hose : { Bays[Index].Hose, Bays[Index].OtherHose })
		{
			if (Hose.IsValid())
			{
				Hose->Destroy();
			}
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
		Bay.bFluid = Platform->mFreightCargoType == EFreightCargoType::FCT_Liquid;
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
	const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	if (!Platform)
	{
		return;
	}

	// Repères du quai dans le jeu (Build_TrainDockingStation et sa version fluide) : 16 m sur 34, la voie au milieu à
	// hauteur 0, le bac toujours du côté +Y, ses entrées et sorties à 16 m de la voie. Le bord du bac n'est écrit nulle
	// part : on relève le profil du quai vu de dessus, de la voie vers le bac, et le bac est la première marche haute.
	const FTransform& Base = Platform->GetActorTransform();
	const FCollisionObjectQueryParams Anything(FCollisionObjectQueryParams::AllObjects);
	double EdgeY = 0.0;
	double TopZ = 0.0;
	bool bFound = false;
	FString Profile;
	for (const bool bPrecise : { true, false })
	{
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(WagonRoutingTank), bPrecise);
		Profile += bPrecise ? TEXT("précis") : TEXT(" ; simple");
		for (double Y = ProfileStart; Y <= ProfileEnd && !bFound; Y += ProfileStep)
		{
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByObjectType(Hit, Base.TransformPosition(FVector(0.0, Y, ProfileTop)),
				Base.TransformPosition(FVector(0.0, Y, -50.0)), Anything, Query) && !Hit.bStartPenetrating;
			const double Z = bHit ? Base.InverseTransformPosition(Hit.ImpactPoint).Z : -1.0;
			Profile += FString::Printf(TEXT(" %.0f:%.0f"), Y, Z);
			if (Z >= TankMinHeight)
			{
				bFound = true;
				EdgeY = Y;
				TopZ = Z;
			}
		}
		if (bFound)
		{
			break;
		}
	}
	if (!bFound)
	{
		// Aperçu du pistolet de construction, ou quai pas encore fini de poser : on réessaie au prochain passage.
		if (!Bay.bReportedNoTank)
		{
			Bay.bReportedNoTank = true;
			UE_LOG(LogWagonRouting, Log, TEXT("%s : bac pas encore mesurable, nouvel essai chaque seconde. Profil (distance:hauteur) %s"), *GetNameSafe(Platform), *Profile);
		}
		return;
	}
	Bay.Anchor = Base.TransformPosition(FVector(0.0, EdgeY + 50.0, TopZ));
	Bay.TowardsTrack = Base.TransformVectorNoScale(FVector(0.0, -1.0, 0.0));

	Bay.Hose = SpawnHose(Bay, Bay.bFluid);
	UE_LOG(LogWagonRouting, Log, TEXT("%s sur %s : bord à %.0f cm de la voie, dessus à %.0f cm. Profil (distance:hauteur) %s"),
		Bay.bFluid ? TEXT("Tuyau posé") : TEXT("Gaine posée"), *GetNameSafe(Platform), EdgeY, TopZ, *Profile);
}

AWRHose* UWRTransferVisuals::SpawnHose(const FWRBay& Bay, bool bFluid) const
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWRHose* Hose = GetWorld()->SpawnActor<AWRHose>(Params);
	if (!Hose)
	{
		return nullptr;
	}
	if (bFluid)
	{
		Hose->SetupPipe(Bay.Anchor, Bay.TowardsTrack);
	}
	else
	{
		Hose->SetupDuct(Bay.Anchor, Bay.TowardsTrack, FindRoofSize());
	}
	return Hose;
}

FVector2D UWRTransferVisuals::FindRoofSize() const
{
	for (TActorIterator<AFGFreightWagon> It(GetWorld()); It; ++It)
	{
		if (const UStaticMesh* Mesh = It->mContainerMeshStandard.LoadSynchronous())
		{
			const FVector Size = Mesh->GetBoundingBox().GetSize();
			UE_LOG(LogWagonRouting, Verbose, TEXT("Conteneur : %s"), *Size.ToString());
			if (Size.GetMin() > 100.0 && Size.GetMax() < 1600.0)
			{
				return FVector2D(FMath::Max(Size.X, Size.Y), FMath::Min(Size.X, Size.Y));
			}
		}
	}
	return FVector2D(1250.0, 420.0);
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
