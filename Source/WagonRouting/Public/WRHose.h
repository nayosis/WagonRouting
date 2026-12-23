#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WRHose.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Raccord posé sur le bac d'un quai de fret. Il s'allonge jusqu'au toit du wagon, s'y branche, puis rentre.
 * Deux formes : un tuyau pour les fluides, une large gaine à soufflet finie par une hotte pour les matériaux.
 * Purement visuel : créé par chaque joueur pour lui-même, jamais répliqué, sans collision.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class WAGONROUTING_API AWRHose : public AActor
{
	GENERATED_BODY()

public:
	AWRHose();

	/** Secondes entre le début du débranchement et le tuyau rentré. */
	static constexpr float UnplugTime = 4.f;

	/** @param InAnchor point du dessus du bac d'où sort le tuyau. @param InTowardsTrack direction horizontale du bac vers la voie. */
	void SetupPipe(const FVector& InAnchor, const FVector& InTowardsTrack);

	/** @param RoofSize toit du conteneur à couvrir : X le long de la voie, Y en travers. */
	void SetupDuct(const FVector& InAnchor, const FVector& InTowardsTrack, const FVector2D& RoofSize);

	/** Point du toit où se branche l'embout. Ignoré tant que le tuyau est sorti, pour qu'il ne saute pas. */
	void SetTarget(const FVector& InRoof);

	/**
	 * Fait avancer l'animation.
	 * @param bPlug sortir et rester branché, ou rentrer
	 * @param bToWagon sens du contenu : vers le wagon (chargement) ou vers le bac (déchargement)
	 * @param bUrgent rentrer vite, parce que le wagon s'en va
	 */
	void Advance(float DeltaTime, bool bPlug, bool bToWagon, bool bUrgent);

	bool IsAtRest() const { return Extend <= 0.f && Down <= 0.f; }

private:
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, UMaterialInterface* Material);

	/** Place une pièce entre deux points, avec le diamètre voulu, quelles que soient les dimensions de son modèle. */
	static void Stretch(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Diameter);

	/** Place un bloc entre deux points : Length le long de la voie, Thickness en travers du trajet. */
	void StretchBlock(UStaticMeshComponent* Part, const FVector& From, const FVector& To, float Length, float Thickness) const;

	UMaterialInterface* MakePaint(const FLinearColor& Color);

	void UpdateShape(bool bToWagon);
	/** Socle et embout. */
	void UpdateFittings(const FVector& Tip);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

	/** Socle, puis les pièces de l'embout ou de la hotte, de bas en haut. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Fittings;

	FVector Anchor = FVector::ZeroVector;
	FVector TowardsTrack = FVector::ForwardVector;
	FVector Roof = FVector::ZeroVector;
	/** Place de l'embout ou de la hotte au repos. */
	FVector Rest = FVector::ZeroVector;

	bool bDuct = false;
	/** Taille de la hotte : X le long de la voie, Y en travers. */
	FVector2D HoodSize = FVector2D::ZeroVector;

	/** 0 = rentré, 1 = au-dessus du wagon. */
	float Extend = 0.f;
	/** 0 = au-dessus du toit, 1 = branché. */
	float Down = 0.f;
	float FlowTime = 0.f;
};
