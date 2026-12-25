#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WRTransferVisuals.generated.h"

class AFGBuildableTrainPlatformCargo;
class AFGRailroadVehicle;
class UPrimitiveComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
struct FAnimInstanceProxyTrainDocking;

/** État d'affichage d'une pièce du quai, relevé pendant que la grue travaille. */
struct FWRPart
{
	TWeakObjectPtr<UPrimitiveComponent> Component;
	bool bVisible = true;
	bool bHidden = false;
	bool bTicking = false;
};

/** Ce que le mod sait d'un quai de fret, pour l'affichage seulement. */
struct FWRBay
{
	TWeakObjectPtr<AFGBuildableTrainPlatformCargo> Platform;

	/** Milieu du quai, sur la voie, et direction de la voie. */
	FVector Center = FVector::ZeroVector;
	FVector Along = FVector::ForwardVector;

	/** Wagon que ce quai sert, et s'il est arrêté devant un autre quai (wagon dévié). */
	TWeakObjectPtr<AFGRailroadVehicle> Vehicle;
	bool bDiverted = false;
	/** Wagon dévié : le quai du même type devant lequel il est arrêté, dont la grue bouge. Vide si aucun ne convient. */
	TWeakObjectPtr<AFGBuildableTrainPlatformCargo> Crane;

	/** Quai qui prête son transfert à la grue de celui-ci. */
	TWeakObjectPtr<AFGBuildableTrainPlatformCargo> Source;
	/** Copie du conteneur de la grue, montrée pendant un prêt : celui du jeu reste réservé aux transferts du quai lui-même. */
	TWeakObjectPtr<UStaticMeshComponent> Container;

	/** Le conteneur de la grue du jeu n'est pas dessiné, son quai servant un wagon dévié. */
	bool bContainerMasked = false;
	bool bContainerCastShadow = true;

	/** Pour le journal : position au repos de l'attache de la grue, et chemin le plus long parcouru pendant le prêt. */
	FVector HookRest = FVector::ZeroVector;
	double HookTravel = 0.0;
	bool bContainerShown = false;
	/** Ce quai a servi un wagon dévié ou prêté sa grue : les changements d'état de sa grue sont écrits dans le journal. */
	bool bTraced = false;
	int32 TracedState = -1;

	/** Transfert que la grue de ce quai montre : durée écoulée, pièces relevées à son début, animation suivie. */
	float WorkTime = 0.f;
	int32 WorkSecond = -1;
	TArray<FWRPart> Parts;
	TWeakObjectPtr<UObject> Animation;
	FString AnimationState;
};

/**
 * Fait bouger la grue du quai devant lequel un wagon dévié est arrêté, au lieu de celle du quai qui le sert.
 *
 * Tout se déduit de ce que le jeu réplique déjà (véhicule accosté et état de chaque quai) : chaque joueur
 * l'affiche pour lui-même, et rien ne change dans les transferts. N'existe pas sur un serveur dédié.
 * Un wagon servi par le quai d'en face garde exactement l'affichage du jeu.
 *
 * Déclarée friend de AFGBuildableTrainPlatform et AFGBuildableTrainPlatformCargo dans Config/AccessTransformers.ini.
 */
UCLASS()
class WAGONROUTING_API UWRTransferVisuals : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** À appeler une seule fois, au démarrage du module. */
	static void InstallHooks();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** Quais construits ou détruits depuis la dernière fois. */
	void ScanBays();

	/** Le wagon de ce quai est-il dévié, et quelle grue doit bouger ? */
	void UpdateRoute(FWRBay& Bay);
	/** Fait suivre à la grue de ce quai le transfert du quai Source, ou la rend au jeu. */
	void UpdateCrane(FWRBay& Bay, AFGBuildableTrainPlatformCargo* Source);
	void UpdateContainer(FWRBay& Bay, const AFGBuildableTrainPlatformCargo& Source);
	static void MaskContainer(FWRBay& Bay, bool bMask);

	/** Remplace le calcul de l'animation d'une grue par celui du transfert qu'elle doit montrer. */
	static void PreUpdateBorrowed(TFunctionRef<void()> PreUpdate, FAnimInstanceProxyTrainDocking& Proxy,
		AFGBuildableTrainPlatformCargo& Crane, const AFGBuildableTrainPlatformCargo& Source);

	/** Tant que la grue travaille, remet les pièces que le jeu arrête ou cache, et suit l'animation dans le journal. */
	static void KeepWorking(FWRBay& Bay, float DeltaTime);
	/** États en cours de l'animation, pour le journal. */
	static FString DescribeAnimation(const USkeletalMeshComponent& Crane);
	/** Écrit dans le journal ce que l'animation de la grue reçoit, à chaque changement. */
	static void TraceCrane(FWRBay& Bay, const FAnimInstanceProxyTrainDocking& Proxy);

	FWRBay* FindBay(const AFGBuildableTrainPlatformCargo* Platform);

	TArray<FWRBay> Bays;
	float TimeToScan = 0.f;
};
