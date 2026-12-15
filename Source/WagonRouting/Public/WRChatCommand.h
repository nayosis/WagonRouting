#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "WRChatCommand.generated.h"

/**
 * Commande de chat du prototype :
 *   /wr set "<train>" "<gare>" <wagon> <quai|auto|aucun>
 *   /wr show "<train>" "<gare>"
 *   /wr clear "<train>" "<gare>"
 *   /wr list
 */
UCLASS()
class WAGONROUTING_API AWRChatCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AWRChatCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

	/** Recolle les arguments puis les redécoupe en gardant ensemble ce qui est entre guillemets. */
	static TArray<FString> Tokenize(const TArray<FString>& Arguments);
};
