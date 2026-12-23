#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WRHose.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Tuyau posé sur le bac d'un quai de fret. Il s'allonge jusqu'au toit du wagon, s'y branche, puis rentre.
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
	void Setup(const FVector& InAnchor, const FVector& InTowardsTrack);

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

	void UpdateShape(bool bToWagon);

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

	/** Socle, puis les trois bagues de l'embout. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Fittings;

	FVector Anchor = FVector::ZeroVector;
	FVector TowardsTrack = FVector::ForwardVector;
	FVector Roof = FVector::ZeroVector;

	/** 0 = rentré, 1 = au-dessus du wagon. */
	float Extend = 0.f;
	/** 0 = au-dessus du toit, 1 = branché. */
	float Down = 0.f;
	float FlowTime = 0.f;
};
