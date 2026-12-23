#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "WRStopInfo.generated.h"

class AFGTrain;
class AFGTrainStationIdentifier;
class UFGItemDescriptor;

UENUM()
enum class EWRPlatformKind : uint8
{
	/** Quai sans fret : aucun wagon ne peut y être envoyé. */
	Empty,
	Load,
	Unload
};

/** Un wagon de fret du train, vu par l'interface. L'index dans la liste + 1 = numéro du wagon. */
USTRUCT()
struct WAGONROUTING_API FWRWagonInfo
{
	GENERATED_BODY()

	/** Objet le plus présent dans le wagon, vide si le wagon est vide. */
	UPROPERTY()
	TSubclassOf<UFGItemDescriptor> Item;

	/** Quantité de cet objet (en litres pour un fluide). */
	UPROPERTY()
	int32 Amount = 0;

	/** true si le wagon contient d'autres objets que Item. */
	UPROPERTY()
	bool bMixed = false;

	/** Quai d'en face, utilisé en « Auto ». 0 = aucun quai de fret en face. */
	UPROPERTY()
	int32 AutoPlatform = 0;

	/** Quais de fret où ce wagon ne peut pas aller : son contenu est solide et le quai fluide, ou l'inverse. */
	UPROPERTY()
	TArray<int32> BlockedPlatforms;

	/** Règle : WRAuto, 0 = aucun quai, sinon numéro du quai. */
	UPROPERTY()
	int32 Rule = -1;
};

/** Tout ce que l'interface affiche pour un train à une gare. Calculé par le serveur, envoyé au joueur qui le demande. */
USTRUCT()
struct WAGONROUTING_API FWRStopInfo
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AFGTrain> Train = nullptr;

	UPROPERTY()
	TObjectPtr<AFGTrainStationIdentifier> Station = nullptr;

	UPROPERTY()
	TArray<FWRWagonInfo> Wagons;

	/** Index 0 = quai 1, collé à la gare. */
	UPROPERTY()
	TArray<EWRPlatformKind> Platforms;

	/** Valeur de Rule pour un wagon sans règle. */
	static constexpr int32 WRAuto = -1;

	/** Côté serveur seulement. @return false si le train ou la gare n'existe plus. */
	static bool Build(AFGTrain* InTrain, AFGTrainStationIdentifier* InStation, FWRStopInfo& OutInfo);
};
