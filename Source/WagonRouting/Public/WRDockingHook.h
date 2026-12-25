#pragma once

#include "CoreMinimal.h"

class AFGBuildableRailroadStation;
class AFGBuildableTrainPlatform;
class AFGFreightWagon;
class AFGLocomotive;
class AFGRailroadVehicle;
class AFGTrain;

/**
 * Remplace l'appariement géométrique « wagon n -> quai n » par la table du couple (train, gare),
 * et sert plusieurs wagons à la suite sur un même quai.
 *
 * Déclarée friend de AFGBuildableRailroadStation, AFGBuildableTrainPlatform et AFGBuildableTrainPlatformCargo dans Config/AccessTransformers.ini.
 * Doit rester une « class » (et pas une « struct ») : l'Access Transformer génère « friend class FWRDockingHook; »,
 * et MSVC refuse le mélange des deux (C4099, traité comme une erreur).
 */
class WAGONROUTING_API FWRDockingHook
{
public:
	static void Install();

	static FString GetTrainName(const AFGLocomotive* Locomotive);
	static FString GetStationName(const AFGBuildableRailroadStation* Station);

	/** Solide avec solide, fluide avec fluide. Un wagon vide va partout. false aussi pour un quai sans fret. */
	static bool CanServe(const AFGFreightWagon* Wagon, const AFGBuildableTrainPlatform* Platform);

	/** Quais à partir de la sortie de la gare, dans l'ordre (index 0 = quai 1, collé à la gare). */
	static void CollectPlatforms(AFGBuildableRailroadStation* Station, TArray<AFGBuildableTrainPlatform*>& OutPlatforms);

	/** Véhicules depuis la locomotive (index 0), dans la direction des quais. Le véhicule i est en face du quai i. */
	static void CollectVehicles(AFGLocomotive* Locomotive, const TArray<AFGBuildableTrainPlatform*>& Platforms, TArray<AFGRailroadVehicle*>& OutVehicles);

	/**
	 * Même ordre que CollectVehicles, pour un train qui n'est pas en gare : on part de la locomotive de tête,
	 * vers les wagons. Côté serveur seulement. Un train avec une locomotive à chaque bout peut accoster dans
	 * l'autre sens : l'ordre réel est alors inversé.
	 */
	static void CollectVehiclesAwayFromStation(const AFGTrain* Train, TArray<AFGRailroadVehicle*>& OutVehicles);

private:
	/** Ajoute à OutVehicles la rame qui commence à Next, en s'éloignant de Start. */
	static void WalkFrom(AFGRailroadVehicle* Start, AFGRailroadVehicle* Next, TArray<AFGRailroadVehicle*>& OutVehicles);

	/** @return true si le mod a pris en charge l'accostage (OutResult = valeur de retour à renvoyer). */
	static bool TryDockWithTable(AFGBuildableRailroadStation* Station, AFGLocomotive* Locomotive, bool& OutResult);

	/** @return true si le quai a encore un wagon à servir : on l'accoste et la gare n'est pas prévenue. */
	static bool HandlePlatformComplete(AFGBuildableRailroadStation* Station, AFGBuildableTrainPlatform* Platform);

	/** Accoste le wagon suivant après une courte pause, une fois le transfert précédent rangé par le jeu. */
	static void ScheduleNext(TWeakObjectPtr<AFGBuildableRailroadStation> Station, TWeakObjectPtr<AFGBuildableTrainPlatform> Platform,
		TWeakObjectPtr<AFGRailroadVehicle> Next, float Waited);
	static void DockNext(TWeakObjectPtr<AFGBuildableRailroadStation> WeakStation, TWeakObjectPtr<AFGBuildableTrainPlatform> WeakPlatform,
		TWeakObjectPtr<AFGRailroadVehicle> WeakNext, float Waited);
};
