#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "WRChatCommand.generated.h"

/**
 * Commande de chat (« aucun » est accepté comme « none ») :
 *   /wr set "<train>" "<station>" <car> <platform|auto|none>
 *   /wr show "<train>" "<station>"
 *   /wr clear "<train>" "<station>"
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
