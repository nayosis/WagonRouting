#pragma once

#include "CoreMinimal.h"
#include "WRTypes.generated.h"

/** Une règle : le wagon N va au quai K (K = 0 : wagon ignoré). Un wagon sans règle est en « Auto ». */
USTRUCT()
struct WAGONROUTING_API FWRWagonRule
{
	GENERATED_BODY()

	/** Numéro du wagon de fret, 1 = le plus proche de la locomotive qui accoste. Les locomotives ne comptent pas. */
	UPROPERTY(SaveGame)
	int32 Wagon = 0;

	/** Numéro du quai, 1 = collé à la gare, en suivant la sortie de la gare. 0 = aucun quai (wagon ignoré). */
	UPROPERTY(SaveGame)
	int32 Platform = 0;
};

/** Table de routage pour un couple (train, gare). */
USTRUCT()
struct WAGONROUTING_API FWRRoutingTable
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FString TrainName;

	UPROPERTY(SaveGame)
	FString StationName;

	UPROPERTY(SaveGame)
	TArray<FWRWagonRule> Rules;

	bool Matches(const FString& Train, const FString& Station) const;

	/** @return true si le wagon a une règle (quai dans OutPlatform, 0 = ignoré) ; false = Auto. */
	bool FindRule(int32 Wagon, int32& OutPlatform) const;

	void SetRule(int32 Wagon, int32 Platform);
	void ClearRule(int32 Wagon);

	/** Texte lisible, une règle par wagon, pour la commande /wr show. */
	FString Describe() const;
};
