#pragma once

#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "WRGameWorldModule.generated.h"

/**
 * Module de monde du mod : enregistre le sous-système et la commande /wr.
 * Dans l'éditeur, créer un Blueprint enfant nommé RootGameWorld_WagonRouting à la racine du contenu du mod,
 * avec « Root Module » coché (voir README).
 */
UCLASS(Blueprintable)
class WAGONROUTING_API UWRGameWorldModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UWRGameWorldModule();
};
