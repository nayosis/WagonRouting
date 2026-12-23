#pragma once

#include "CoreMinimal.h"

class AFGBuildableRailroadStation;
class AFGBuildableTrainPlatform;
class AFGLocomotive;
class AFGRailroadVehicle;

/**
 * Remplace l'appariement géométrique « wagon n -> quai n » par la table du couple (train, gare),
 * et sert plusieurs wagons à la suite sur un même quai.
 *
 * Déclarée friend de AFGBuildableRailroadStation et AFGBuildableTrainPlatform dans Config/AccessTransformers.ini.
 * Doit rester une « class » (et pas une « struct ») : l'Access Transformer génère « friend class FWRDockingHook; »,
 * et MSVC refuse le mélange des deux (C4099, traité comme une erreur).
 */
class WAGONROUTING_API FWRDockingHook
{
public:
	static void Install();

	static FString GetTrainName(const AFGLocomotive* Locomotive);
	static FString GetStationName(const AFGBuildableRailroadStation* Station);

	/** Quais à partir de la sortie de la gare, dans l'ordre (index 0 = quai 1, collé à la gare). */
	static void CollectPlatforms(AFGBuildableRailroadStation* Station, TArray<AFGBuildableTrainPlatform*>& OutPlatforms);

	/** Véhicules depuis la locomotive (index 0), dans la direction des quais. Le véhicule i est en face du quai i. */
	static void CollectVehicles(AFGLocomotive* Locomotive, const TArray<AFGBuildableTrainPlatform*>& Platforms, TArray<AFGRailroadVehicle*>& OutVehicles);

private:
	/** @return true si le mod a pris en charge l'accostage (OutResult = valeur de retour à renvoyer). */
	static bool TryDockWithTable(AFGBuildableRailroadStation* Station, AFGLocomotive* Locomotive, bool& OutResult);

	/** @return true si le quai a encore un wagon à servir : on l'accoste et la gare n'est pas prévenue. */
	static bool HandlePlatformComplete(AFGBuildableRailroadStation* Station, AFGBuildableTrainPlatform* Platform);
};
