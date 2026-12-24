#include "WRChatCommand.h"

#include "Command/CommandSender.h"
#include "WRRuleSubsystem.h"
#include "WRText.h"

AWRChatCommand::AWRChatCommand()
{
	CommandName = TEXT("wr");
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = false;
	Usage = FText::FromString(TEXT("/wr set \"<train>\" \"<station>\" <car> <platform|auto|none> | /wr show \"<train>\" \"<station>\" | /wr clear \"<train>\" \"<station>\" | /wr list"));
}

TArray<FString> AWRChatCommand::Tokenize(const TArray<FString>& Arguments)
{
	const FString Line = FString::Join(Arguments, TEXT(" "));
	TArray<FString> Tokens;
	FString Current;
	bool bInQuotes = false;
	bool bHasToken = false;
	for (const TCHAR Char : Line)
	{
		if (Char == TEXT('"'))
		{
			bInQuotes = !bInQuotes;
			bHasToken = true;
		}
		else if (FChar::IsWhitespace(Char) && !bInQuotes)
		{
			if (bHasToken)
			{
				Tokens.Add(Current);
				Current.Reset();
				bHasToken = false;
			}
		}
		else
		{
			Current.AppendChar(Char);
			bHasToken = true;
		}
	}
	if (bHasToken)
	{
		Tokens.Add(Current);
	}
	return Tokens;
}

EExecutionStatus AWRChatCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AWRRuleSubsystem* Rules = AWRRuleSubsystem::Get(this);
	if (!Rules)
	{
		Sender->SendChatMessage(WRText::Pick(TEXT("Wagon Routing: subsystem not found (is the mod loaded on the server?)"), TEXT("Wagon Routing : sous-système introuvable (le mod est-il chargé côté serveur ?)")), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const TArray<FString> Args = Tokenize(Arguments);
	const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString();

	if (Verb == TEXT("list"))
	{
		if (Rules->GetTables().Num() == 0)
		{
			Sender->SendChatMessage(WRText::Pick(TEXT("No routing table."), TEXT("Aucune table de routage.")));
		}
		for (const FWRRoutingTable& Table : Rules->GetTables())
		{
			Sender->SendChatMessage(Table.Describe());
		}
		return EExecutionStatus::COMPLETED;
	}

	if ((Verb == TEXT("show") || Verb == TEXT("clear")) && Args.Num() == 3)
	{
		if (Verb == TEXT("clear"))
		{
			const bool bRemoved = Rules->RemoveTable(Args[1], Args[2]);
			Sender->SendChatMessage(bRemoved ? WRText::Pick(TEXT("Table removed: back to normal game behaviour."), TEXT("Table supprimée : comportement normal du jeu.")) : WRText::Pick(TEXT("No table for this train and station."), TEXT("Pas de table pour ce train et cette gare.")));
			return EExecutionStatus::COMPLETED;
		}
		const FWRRoutingTable* Table = Rules->FindTable(Args[1], Args[2]);
		Sender->SendChatMessage(Table ? Table->Describe() : FString(WRText::Pick(TEXT("No table for this train and station."), TEXT("Pas de table pour ce train et cette gare."))));
		return EExecutionStatus::COMPLETED;
	}

	if (Verb == TEXT("set") && Args.Num() == 5)
	{
		const int32 Wagon = FCString::Atoi(*Args[3]);
		if (Wagon < 1)
		{
			Sender->SendChatMessage(WRText::Pick(TEXT("Invalid car number (1 = closest to the locomotive)."), TEXT("Numéro de wagon invalide (1 = le plus proche de la locomotive).")), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const FString Target = Args[4].ToLower();
		FWRRoutingTable& Table = Rules->FindOrAddTable(Args[1], Args[2]);
		if (Target == TEXT("auto"))
		{
			Table.ClearRule(Wagon);
		}
		else if (Target == TEXT("aucun") || Target == TEXT("none"))
		{
			Table.SetRule(Wagon, 0);
		}
		else
		{
			const int32 Platform = FCString::Atoi(*Target);
			if (Platform < 1)
			{
				Sender->SendChatMessage(WRText::Pick(TEXT("Invalid platform: a number (1 = next to the station), auto or none."), TEXT("Quai invalide : un numéro (1 = collé à la gare), auto ou aucun.")), FLinearColor::Red);
				return EExecutionStatus::BAD_ARGUMENTS;
			}
			Table.SetRule(Wagon, Platform);
		}
		Sender->SendChatMessage(Table.Describe());
		return EExecutionStatus::COMPLETED;
	}

	PrintCommandUsage(Sender);
	return EExecutionStatus::BAD_ARGUMENTS;
}
