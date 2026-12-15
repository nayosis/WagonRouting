#include "WRTypes.h"

bool FWRRoutingTable::Matches(const FString& Train, const FString& Station) const
{
	return TrainName.Equals(Train, ESearchCase::IgnoreCase) && StationName.Equals(Station, ESearchCase::IgnoreCase);
}

bool FWRRoutingTable::FindRule(int32 Wagon, int32& OutPlatform) const
{
	for (const FWRWagonRule& Rule : Rules)
	{
		if (Rule.Wagon == Wagon)
		{
			OutPlatform = Rule.Platform;
			return true;
		}
	}
	return false;
}

void FWRRoutingTable::SetRule(int32 Wagon, int32 Platform)
{
	for (FWRWagonRule& Rule : Rules)
	{
		if (Rule.Wagon == Wagon)
		{
			Rule.Platform = Platform;
			return;
		}
	}
	FWRWagonRule& NewRule = Rules.AddDefaulted_GetRef();
	NewRule.Wagon = Wagon;
	NewRule.Platform = Platform;
	Rules.Sort([](const FWRWagonRule& A, const FWRWagonRule& B) { return A.Wagon < B.Wagon; });
}

void FWRRoutingTable::ClearRule(int32 Wagon)
{
	Rules.RemoveAll([Wagon](const FWRWagonRule& Rule) { return Rule.Wagon == Wagon; });
}

FString FWRRoutingTable::Describe() const
{
	if (Rules.Num() == 0)
	{
		return FString::Printf(TEXT("%s @ %s : tous les wagons en auto"), *TrainName, *StationName);
	}
	TArray<FString> Parts;
	for (const FWRWagonRule& Rule : Rules)
	{
		Parts.Add(Rule.Platform > 0
			? FString::Printf(TEXT("wagon %d -> quai %d"), Rule.Wagon, Rule.Platform)
			: FString::Printf(TEXT("wagon %d -> aucun"), Rule.Wagon));
	}
	return FString::Printf(TEXT("%s @ %s : %s (autres wagons en auto)"), *TrainName, *StationName, *FString::Join(Parts, TEXT(", ")));
}
