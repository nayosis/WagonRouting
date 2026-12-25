#include "WRTransferVisuals.h"

#include "WagonRoutingModule.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimStateMachineTypes.h"
#include "Buildables/Animation/FGAnimInstanceTrainDocking.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFreightWagon.h"
#include "FGRailroadVehicle.h"
#include "FGTrainPlatformConnection.h"
#include "Misc/ScopeExit.h"
#include "Patching/NativeHookManager.h"

namespace
{
	constexpr float ScanInterval = 1.f;

	/** Un quai fait 16 m de long. Plus près que ça de son propre quai, un wagon n'est pas dévié. */
	constexpr double OwnDistance = 1100.0;
	/** Un wagon est en face d'un quai en deçà de ces écarts, un peu de marge comprise pour un train arrêté de travers. */
	constexpr double FacingAlong = 850.0;
	constexpr double FacingAside = 300.0;
	constexpr double FacingHeight = 600.0;

	/** Les pièces de la grue sont relevées après ce temps de transfert, une fois qu'elle est en mouvement. */
	constexpr float PartsDelay = 1.f;

	bool IsTransferring(ETrainPlatformDockingStatus Status)
	{
		return Status == ETrainPlatformDockingStatus::ETPDS_Loading || Status == ETrainPlatformDockingStatus::ETPDS_Unloading;
	}

	bool IsShown(const USceneComponent& Component)
	{
		return Component.IsVisible() && !Component.bHiddenInGame;
	}
}

void UWRTransferVisuals::InstallHooks()
{
	if (IsRunningDedicatedServer())
	{
		return; // Personne ne regarde les grues.
	}

	// Avant chaque image, l'animation de la grue recopie l'état de son quai : c'est là qu'on lui donne celui d'un autre.
	static FAnimInstanceProxyTrainDocking Sample;
	SUBSCRIBE_METHOD_VIRTUAL(FAnimInstanceProxyTrainDocking::PreUpdate, &Sample,
		[](TCallScope<void(*)(FAnimInstanceProxyTrainDocking*, UAnimInstance*, float)>& Scope, FAnimInstanceProxyTrainDocking* Proxy, UAnimInstance* Instance, float DeltaSeconds)
		{
			AFGBuildableTrainPlatformCargo* Platform = Instance ? Cast<AFGBuildableTrainPlatformCargo>(Instance->GetOwningActor()) : nullptr;
			const UWorld* World = Platform ? Platform->GetWorld() : nullptr;
			UWRTransferVisuals* Visuals = World ? World->GetSubsystem<UWRTransferVisuals>() : nullptr;
			FWRBay* Bay = Visuals ? Visuals->FindBay(Platform) : nullptr;
			if (!Bay)
			{
				return;
			}
			if (const AFGBuildableTrainPlatformCargo* Source = Bay->Source.Get())
			{
				PreUpdateBorrowed([&]() { Scope(Proxy, Instance, DeltaSeconds); }, *Proxy, *Platform, *Source);
			}
			else if (Bay->bDiverted)
			{
				// Ce quai sert un wagon arrêté ailleurs : sa grue reste au repos. Le transfert, mené par des minuteries, n'en sait rien.
				Scope(Proxy, Instance, DeltaSeconds);
				Proxy->DockingStatus = ETrainPlatformDockingStatus::ETPDS_None;
				Proxy->ShouldEnterTransferState = false;
				Proxy->IsFullLoad = false;
				Proxy->IsFullUnload = false;
				// Valeur du jeu pour un quai qui a du courant et rien à faire.
				Proxy->ShouldEnterOfflineState = true;
			}
			else if (Bay->bTraced)
			{
				Scope(Proxy, Instance, DeltaSeconds);
			}
			if (Bay->bTraced)
			{
				TraceCrane(*Bay, *Proxy);
			}
		});

	UE_LOG(LogWagonRouting, Log, TEXT("Hook des grues installé"));
}

void UWRTransferVisuals::PreUpdateBorrowed(TFunctionRef<void()> PreUpdate, FAnimInstanceProxyTrainDocking& Proxy,
	AFGBuildableTrainPlatformCargo& Crane, const AFGBuildableTrainPlatformCargo& Source)
{
	// Le jeu calcule lui-même l'animation, décalage du wagon compris, comme si ce quai menait le transfert.
	// Le prêt ne dure que le temps de cet appel, sur le fil principal : ni le réseau ni la sauvegarde ne le voient.
	const TObjectPtr<AFGRailroadVehicle> Vehicle = Crane.mDockedRailroadVehicle;
	const ETrainPlatformDockingStatus Status = Crane.mPlatformDockingStatus;
	const uint8 bFullLoad = Crane.mIsFullLoad;
	const uint8 bFullUnload = Crane.mIsFullUnload;
	const uint8 bCanLoad = Crane.mCanLoadAny;
	const uint8 bCanUnload = Crane.mCanUnloadAny;
	const uint8 bLoadMode = Crane.mIsInLoadMode;
	const uint8 bLoadUnloading = Crane.mIsLoadUnloading;
	{
		ON_SCOPE_EXIT
		{
			Crane.mDockedRailroadVehicle = Vehicle;
			Crane.mPlatformDockingStatus = Status;
			Crane.mIsFullLoad = bFullLoad;
			Crane.mIsFullUnload = bFullUnload;
			Crane.mCanLoadAny = bCanLoad;
			Crane.mCanUnloadAny = bCanUnload;
			Crane.mIsInLoadMode = bLoadMode;
			Crane.mIsLoadUnloading = bLoadUnloading;
		};
		Crane.mDockedRailroadVehicle = Source.mDockedRailroadVehicle;
		Crane.mPlatformDockingStatus = Source.mPlatformDockingStatus;
		Crane.mIsFullLoad = Source.mIsFullLoad;
		Crane.mIsFullUnload = Source.mIsFullUnload;
		Crane.mCanLoadAny = Source.mCanLoadAny;
		Crane.mCanUnloadAny = Source.mCanUnloadAny;
		Crane.mIsInLoadMode = Source.mIsInLoadMode;
		Crane.mIsLoadUnloading = Source.mIsLoadUnloading;
		PreUpdate();
	}

	// C'est le courant du quai qui transfère qui compte : sans lui, le jeu suspend le transfert.
	if (Crane.HasPower() != Source.HasPower())
	{
		Proxy.HasPower = Source.HasPower();
		Proxy.ShouldEnterOfflineState = !Source.HasPower();
	}
}

void UWRTransferVisuals::KeepWorking(FWRBay& Bay, float DeltaTime)
{
	const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	USkeletalMeshComponent* Crane = Platform ? Platform->mMagicBoxSkelMeshComponent.Get() : nullptr;
	const AFGBuildableTrainPlatformCargo* Worker = Bay.Source.IsValid() ? Bay.Source.Get() : Bay.bDiverted ? nullptr : Platform;
	if (!Bay.bTraced || !Crane || !Worker || !Worker->GetDockedActor() || !IsTransferring(Worker->GetDockingStatus()))
	{
		Bay.WorkTime = 0.f;
		Bay.WorkSecond = -1;
		Bay.Parts.Reset();
		return;
	}
	if (!Worker->HasPower())
	{
		return; // Le jeu arrête la grue exprès.
	}
	Bay.WorkTime += DeltaTime;

	if (Bay.Parts.Num() == 0 && Bay.WorkTime >= PartsDelay)
	{
		TInlineComponentArray<UPrimitiveComponent*> Components(Platform);
		for (UPrimitiveComponent* Component : Components)
		{
			if (Component == Platform->mCargoMeshComponent || Component == Bay.Container.Get())
			{
				continue; // Le conteneur apparaît et disparaît normalement pendant le transfert.
			}
			FWRPart& Part = Bay.Parts.AddDefaulted_GetRef();
			Part.Component = Component;
			Part.bVisible = Component->IsVisible();
			Part.bHidden = Component->bHiddenInGame;
			Part.bTicking = Component->IsComponentTickEnabled();
		}
	}
	for (FWRPart& Part : Bay.Parts)
	{
		UPrimitiveComponent* Component = Part.Component.Get();
		if (!Component || (Component->IsVisible() == Part.bVisible && Component->bHiddenInGame == Part.bHidden && Component->IsComponentTickEnabled() == Part.bTicking))
		{
			continue;
		}
		// Seules la grue et sa doublure fixe sont remises en place ; le reste est seulement noté.
		const bool bRestore = Component == Crane || Component->GetName().Contains(TEXT("SkeletalMeshProxy"));
		UE_LOG(LogWagonRouting, Log, TEXT("Grue de %s à %.2f s : %s changé par le jeu (visible %d -> %d, caché %d -> %d, animé %d -> %d)%s"),
			*GetNameSafe(Platform), Bay.WorkTime, *Component->GetName(), Part.bVisible, Component->IsVisible(), Part.bHidden, int32(Component->bHiddenInGame),
			Part.bTicking, Component->IsComponentTickEnabled(), bRestore ? TEXT(", remis en place") : TEXT(""));
		if (bRestore)
		{
			Component->SetVisibility(Part.bVisible);
			Component->SetHiddenInGame(Part.bHidden);
			Component->SetComponentTickEnabled(Part.bTicking);
		}
		else
		{
			Part.bVisible = Component->IsVisible();
			Part.bHidden = Component->bHiddenInGame;
			Part.bTicking = Component->IsComponentTickEnabled();
		}
	}

	// Journal : un relevé par seconde, et un à chaque changement d'animation.
	const FString State = DescribeAnimation(*Crane);
	const int32 Second = FMath::FloorToInt32(Bay.WorkTime);
	if (Second == Bay.WorkSecond && State == Bay.AnimationState && Bay.Animation.Get() == Crane->GetAnimInstance())
	{
		return;
	}
	const bool bReplaced = Bay.WorkSecond >= 0 && Bay.Animation.Get() != Crane->GetAnimInstance();
	Bay.WorkSecond = Second;
	Bay.AnimationState = State;
	Bay.Animation = Crane->GetAnimInstance();
	const UStaticMeshComponent* Container = Platform->mCargoMeshComponent;
	const FVector Hook = Container ? Platform->GetActorTransform().InverseTransformPosition(Crane->GetSocketLocation(Container->GetAttachSocketName())) : FVector::ZeroVector;
	UE_LOG(LogWagonRouting, Log, TEXT("Grue de %s à %.2f s : attache %s, %s%s, pause %d, squelette figé %d, conteneur %d, dessinée il y a %.2f s"),
		*GetNameSafe(Platform), Bay.WorkTime, *Hook.ToCompactString(), *State, bReplaced ? TEXT(" (animation remplacée)") : TEXT(""),
		int32(Crane->bPauseAnims), int32(Crane->bNoSkeletonUpdate), Container ? int32(IsShown(*Container)) : -1,
		Platform->GetWorld()->GetTimeSeconds() - Crane->GetLastRenderTime());
}

FString UWRTransferVisuals::DescribeAnimation(const USkeletalMeshComponent& Crane)
{
	const UAnimInstance* Instance = Crane.GetAnimInstance();
	const IAnimClassInterface* Class = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	FString Result = Class ? FString() : TEXT("sans machine à états");
	if (Class)
	{
		for (const FBakedAnimationStateMachine& Machine : Class->GetBakedStateMachines())
		{
			const int32 Index = Instance->GetStateMachineIndex(Machine.MachineName);
			Result += FString::Printf(TEXT("[%s : %s]"), *Machine.MachineName.ToString(),
				Index != INDEX_NONE ? *const_cast<UAnimInstance*>(Instance)->GetCurrentStateName(Index).ToString() : TEXT("?"));
		}
	}
	return Result;
}

void UWRTransferVisuals::TraceCrane(FWRBay& Bay, const FAnimInstanceProxyTrainDocking& Proxy)
{
	const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	const int32 State = int32(Proxy.DockingStatus) | Proxy.ShouldEnterTransferState << 8 | Proxy.IsFullLoad << 9 | Proxy.IsFullUnload << 10
		| Proxy.HasPower << 11 | Proxy.ShouldEnterOfflineState << 12;
	if (!Platform || State == Bay.TracedState)
	{
		return;
	}
	Bay.TracedState = State;
	UE_LOG(LogWagonRouting, Log, TEXT("Grue de %s : état %d, transfert %d, chargement complet %d, vidage complet %d, courant %d, hors ligne %d, décalage %s (quai : état %d, vidage complet %d)"),
		*GetNameSafe(Platform), int32(Proxy.DockingStatus), int32(Proxy.ShouldEnterTransferState), int32(Proxy.IsFullLoad), int32(Proxy.IsFullUnload),
		int32(Proxy.HasPower), int32(Proxy.ShouldEnterOfflineState), *Proxy.TranslationOffset.ToCompactString(),
		int32(Platform->mPlatformDockingStatus), int32(Platform->mIsFullUnload));
}

bool UWRTransferVisuals::ShouldCreateSubsystem(UObject* Outer) const
{
#if WITH_EDITOR
	return false;
#else
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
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
		ScanBays();
	}

	TMap<const AFGBuildableTrainPlatformCargo*, AFGBuildableTrainPlatformCargo*> Sources;
	for (FWRBay& Bay : Bays)
	{
		UpdateRoute(Bay);
		MaskContainer(Bay, Bay.bDiverted);
		if (const AFGBuildableTrainPlatformCargo* Crane = Bay.Crane.Get())
		{
			Sources.Add(Crane, Bay.Platform.Get());
		}
	}
	for (FWRBay& Bay : Bays)
	{
		UpdateCrane(Bay, Sources.FindRef(Bay.Platform.Get()));
		KeepWorking(Bay, DeltaTime);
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
		}
		else
		{
			Bays.RemoveAtSwap(Index);
		}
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
}

void UWRTransferVisuals::UpdateRoute(FWRBay& Bay)
{
	const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	AFGRailroadVehicle* Vehicle = Platform ? Platform->GetDockedActor() : nullptr;
	if (!Vehicle)
	{
		Bay.Vehicle.Reset();
		Bay.bDiverted = false;
		Bay.Crane.Reset();
		return;
	}
	// La grue ne change pas en cours de transfert.
	if (Vehicle == Bay.Vehicle.Get() && IsTransferring(Platform->GetDockingStatus()))
	{
		return;
	}
	Bay.Vehicle = Vehicle;
	Bay.Crane.Reset();

	const FVector Location = Vehicle->GetActorLocation();
	Bay.bDiverted = FVector::DistSquared(Location, Bay.Center) > FMath::Square(OwnDistance);
	if (!Bay.bDiverted)
	{
		return;
	}
	Bay.bTraced = true;
	const FWRBay* Facing = nullptr;
	double BestAlong = FacingAlong;
	for (const FWRBay& Other : Bays)
	{
		const FVector Offset = Location - Other.Center;
		const double Along = FMath::Abs(Offset | Other.Along);
		const double Aside = FMath::Abs(Offset | (FVector::UpVector ^ Other.Along));
		if (Along < BestAlong && Aside < FacingAside && FMath::Abs(Offset.Z) < FacingHeight)
		{
			BestAlong = Along;
			Facing = &Other;
		}
	}
	// Pas de quai de fret en face, ou un quai de l'autre type (solide / fluide) : aucune grue ne bouge.
	const AFGBuildableTrainPlatformCargo* Crane = Facing ? Facing->Platform.Get() : nullptr;
	if (Crane && Crane != Platform && Crane->mFreightCargoType == Platform->mFreightCargoType)
	{
		Bay.Crane = Facing->Platform;
	}
}

void UWRTransferVisuals::UpdateCrane(FWRBay& Bay, AFGBuildableTrainPlatformCargo* Source)
{
	AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	USkeletalMeshComponent* Crane = Platform ? Platform->mMagicBoxSkelMeshComponent.Get() : nullptr;
	const UStaticMeshComponent* Container = Platform ? Platform->mCargoMeshComponent.Get() : nullptr;
	const USceneComponent* Hook = Container ? Container->GetAttachParent() : nullptr;
	const FVector HookLocation = Hook ? Hook->GetSocketLocation(Container->GetAttachSocketName()) : FVector::ZeroVector;

	if (Source != Bay.Source.Get())
	{
		if (Bay.Source.IsValid())
		{
			UE_LOG(LogWagonRouting, Log, TEXT("Grue de %s rendue : attache déplacée de %.0f cm au plus, conteneur %s"),
				*GetNameSafe(Platform), Bay.HookTravel, Bay.bContainerShown ? TEXT("montré") : TEXT("jamais montré"));
		}
		Bay.Source = Source;
		Bay.HookRest = HookLocation;
		Bay.HookTravel = 0.0;
		Bay.bContainerShown = false;
		if (Source)
		{
			Bay.bTraced = true;
			UE_LOG(LogWagonRouting, Log, TEXT("Grue de %s prêtée à %s : animation %s, conteneur %s attaché à %s (%s)"),
				*GetNameSafe(Platform), *GetNameSafe(Source), Crane && Crane->IsComponentTickEnabled() ? TEXT("active") : TEXT("arrêtée"),
				*GetNameSafe(Container), *GetNameSafe(Hook), Container ? *Container->GetAttachSocketName().ToString() : TEXT("-"));
		}
		else
		{
			if (Crane)
			{
				Crane->SetComponentTickEnabled(true);
				Crane->bPauseAnims = false;
				Crane->bNoSkeletonUpdate = false;
			}
			if (UStaticMeshComponent* Copy = Bay.Container.Get())
			{
				Copy->SetVisibility(false);
			}
		}
	}
	if (!Source)
	{
		return;
	}

	// Le jeu peut arrêter l'animation d'une grue sans transfert ou sans courant : celle-ci suit la grue du quai qui transfère.
	const USkeletalMeshComponent* SourceCrane = Source->mMagicBoxSkelMeshComponent;
	if (Crane && SourceCrane)
	{
		if (Crane->IsComponentTickEnabled() != SourceCrane->IsComponentTickEnabled())
		{
			Crane->SetComponentTickEnabled(SourceCrane->IsComponentTickEnabled());
		}
		Crane->bPauseAnims = SourceCrane->bPauseAnims;
		Crane->bNoSkeletonUpdate = SourceCrane->bNoSkeletonUpdate;
	}
	Bay.HookTravel = FMath::Max(Bay.HookTravel, FVector::Dist(HookLocation, Bay.HookRest));
	UpdateContainer(Bay, *Source);
}

void UWRTransferVisuals::UpdateContainer(FWRBay& Bay, const AFGBuildableTrainPlatformCargo& Source)
{
	// Le jeu montre et cache le conteneur de la grue du quai qui transfère ; il n'est pas dessiné, on recopie son état ici.
	const UStaticMeshComponent* Original = Source.mCargoMeshComponent;
	const bool bShow = Original && IsShown(*Original);
	UStaticMeshComponent* Copy = Bay.Container.Get();
	if (!bShow)
	{
		if (Copy && Copy->IsVisible())
		{
			Copy->SetVisibility(false);
		}
		return;
	}
	if (Copy && Copy->IsVisible())
	{
		return;
	}

	AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	const UStaticMeshComponent* Own = Platform ? Platform->mCargoMeshComponent.Get() : nullptr;
	if (!Own || !Own->GetAttachParent())
	{
		return;
	}
	if (!Copy)
	{
		Copy = NewObject<UStaticMeshComponent>(Platform, NAME_None, RF_Transient);
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetCanEverAffectNavigation(false);
		Copy->SetupAttachment(Own->GetAttachParent(), Own->GetAttachSocketName());
		Copy->SetRelativeTransform(Own->GetRelativeTransform());
		Copy->RegisterComponent();
		Bay.Container = Copy;
	}
	// Le jeu l'a peint aux couleurs du train.
	Copy->SetStaticMesh(Original->GetStaticMesh());
	for (int32 Index = 0; Index < Original->GetNumMaterials(); ++Index)
	{
		Copy->SetMaterial(Index, Original->GetMaterial(Index));
	}
	const TArray<float>& Colors = Original->GetCustomPrimitiveData().Data;
	for (int32 Index = 0; Index < Colors.Num(); ++Index)
	{
		Copy->SetCustomPrimitiveDataFloat(Index, Colors[Index]);
	}
	Copy->SetVisibility(true);
	Bay.bContainerShown = true;
}

void UWRTransferVisuals::MaskContainer(FWRBay& Bay, bool bMask)
{
	const AFGBuildableTrainPlatformCargo* Platform = Bay.Platform.Get();
	UStaticMeshComponent* Container = Platform ? Platform->mCargoMeshComponent.Get() : nullptr;
	if (!Container || bMask == Bay.bContainerMasked)
	{
		return;
	}
	// Sans toucher à sa visibilité, que le jeu gère et qu'on relit.
	Bay.bContainerMasked = bMask;
	if (bMask)
	{
		Bay.bContainerCastShadow = Container->CastShadow;
	}
	Container->SetRenderInMainPass(!bMask);
	Container->SetRenderInDepthPass(!bMask);
	Container->SetCastShadow(!bMask && Bay.bContainerCastShadow);
}

FWRBay* UWRTransferVisuals::FindBay(const AFGBuildableTrainPlatformCargo* Platform)
{
	return Bays.FindByPredicate([Platform](const FWRBay& Bay) { return Bay.Platform.Get() == Platform; });
}
