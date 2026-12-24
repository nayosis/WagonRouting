#include "WRTypes.h"

#include "WRText.h"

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
	const FString Header = FString::Printf(TEXT("%s @ %s%s"), *TrainName, *StationName, WRText::Colon());
	if (Rules.Num() == 0)
	{
		return Header + WRText::Pick(TEXT("all cars on auto"), TEXT("tous les wagons en auto"));
	}
	TArray<FString> Parts;
	for (const FWRWagonRule& Rule : Rules)
	{
		const FString Target = Rule.Platform > 0
			? FString::Printf(TEXT("%s %d"), WRText::Pick(TEXT("platform"), TEXT("quai")), Rule.Platform)
			: FString(WRText::Pick(TEXT("none"), TEXT("aucun")));
		Parts.Add(FString::Printf(TEXT("%s %d -> %s"), WRText::Pick(TEXT("car"), TEXT("wagon")), Rule.Wagon, *Target));
	}
	return Header + FString::Join(Parts, TEXT(", ")) + WRText::Pick(TEXT(" (other cars on auto)"), TEXT(" (autres wagons en auto)"));
}
