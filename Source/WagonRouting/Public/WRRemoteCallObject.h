#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "WRStopInfo.h"
#include "WRRemoteCallObject.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FWROnStopInfoReceived, const FWRStopInfo&);

/**
 * Lien entre l'interface d'un joueur et le serveur. Les quais, l'attelage et les règles n'existent que côté serveur :
 * l'interface demande l'état d'un arrêt, et chaque modification renvoie le nouvel état.
 * En solo, les appels s'exécutent directement.
 */
UCLASS(NotBlueprintable)
class WAGONROUTING_API UWRRemoteCallObject : public UFGRemoteCallObject
{
	GENERATED_BODY()

public:
	UFUNCTION(Server, Reliable)
	void Server_RequestStopInfo(AFGTrain* Train, AFGTrainStationIdentifier* Station);

	/** @param Platform FWRStopInfo::WRAuto, 0 = aucun quai, sinon numéro du quai. */
	UFUNCTION(Server, Reliable)
	void Server_SetRule(AFGTrain* Train, AFGTrainStationIdentifier* Station, int32 Wagon, int32 Platform);

	/** Remet tous les wagons en auto pour ce train et cette gare. */
	UFUNCTION(Server, Reliable)
	void Server_ClearRules(AFGTrain* Train, AFGTrainStationIdentifier* Station);

	UFUNCTION(Client, Reliable)
	void Client_ReceiveStopInfo(const FWRStopInfo& Info);

	/** L'objet du joueur local, ou nullptr si le serveur n'a pas le mod. */
	static UWRRemoteCallObject* GetLocal(const UObject* WorldContext);

	FWROnStopInfoReceived OnStopInfoReceived;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	void SendStopInfo(AFGTrain* Train, AFGTrainStationIdentifier* Station);

	/** Une classe sans propriété répliquée ne peut pas transporter d'appels réseau. */
	UPROPERTY(Replicated, Meta = (NoAutoJson))
	bool mForceNetField_UWRRemoteCallObject = false;
};
