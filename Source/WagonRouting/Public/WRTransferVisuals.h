#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WRTransferVisuals.generated.h"

class AFGBuildableTrainPlatformCargo;
class AFGFreightWagon;
class AFGRailroadVehicle;
class AWRHose;
enum class ETrainPlatformDockingStatus : uint8;

/** Ce que le mod sait d'un quai de fret, pour l'affichage seulement. */
struct FWRBay
{
	TWeakObjectPtr<AFGBuildableTrainPlatformCargo> Platform;

	/** Milieu du quai, sur la voie, et direction de la voie. */
	FVector Center = FVector::ZeroVector;
	FVector Along = FVector::ForwardVector;

	TWeakObjectPtr<AWRHose> Hose;
	/** Le bac n'a pas été trouvé : on ne le dit qu'une fois dans le journal. */
	bool bReportedNoTank = false;

	/** Transfert que ce quai est en train de faire, avec un wagon qui peut être en face d'un autre quai. */
	TWeakObjectPtr<AFGRailroadVehicle> Vehicle;
	ETrainPlatformDockingStatus Status{};
	float Elapsed = 0.f;

	/** Ce que le tuyau de ce quai doit faire à cette image, d'après le quai qui sert le wagon en face. */
	bool bPlug = false;
	bool bToWagon = false;
	/** Wagon sur lequel le tuyau est branché. */
	TWeakObjectPtr<AFGRailroadVehicle> Plugged;
};

/**
 * Remplace la grue des quais de fret par un tuyau, et garde un conteneur sur les wagons vides.
 *
 * Tout se déduit de ce que le jeu réplique déjà (véhicule accosté et état de chaque quai) : chaque joueur
 * l'affiche pour lui-même, et rien ne change dans les transferts. Sur un serveur dédié, seuls les conteneurs
 * sont tenus à jour, pour que leur collision soit la même que chez les joueurs.
 *
 * Déclarée friend de AFGBuildableTrainPlatformCargo et AFGFreightWagon dans Config/AccessTransformers.ini.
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
	/** Quais et wagons construits ou détruits depuis la dernière fois. */
	void Scan();
	void ScanBays();
	void CreateHose(FWRBay& Bay) const;

	static void KeepContainer(AFGFreightWagon* Wagon);
	static void HideCraneContainer(const AFGBuildableTrainPlatformCargo* Platform);
	static float GetTransferTime(const AFGBuildableTrainPlatformCargo* Platform, ETrainPlatformDockingStatus Status);

	/** @return true et le point du toit où brancher le tuyau. */
	static bool FindRoof(const AFGRailroadVehicle* Vehicle, FVector& OutRoof);

	/** Le quai en face du véhicule, ou nullptr. */
	FWRBay* FindBayFacing(const AFGRailroadVehicle* Vehicle);

	bool IsNearCamera(const FVector& Location) const;

	TArray<FWRBay> Bays;
	float TimeToScan = 0.f;
};
