#include "UI/WRChoiceButton.h"

#include "Brushes/SlateColorBrush.h"
#include "Styling/SlateTypes.h"

void UWRChoiceButton::Setup(int32 InWagon, int32 InPlatform, TFunction<void(int32, int32)> InOnChosen)
{
	Wagon = InWagon;
	Platform = InPlatform;
	OnChosen = MoveTemp(InOnChosen);
	OnClicked.AddUniqueDynamic(this, &UWRChoiceButton::HandleClicked);
	SetSelected(false);
}

void UWRChoiceButton::SetSelected(bool bSelected)
{
	const FLinearColor Base = bSelected ? FLinearColor(0.80f, 0.30f, 0.04f) : FLinearColor(0.13f, 0.13f, 0.13f);
	const FLinearColor Hover = bSelected ? FLinearColor(0.90f, 0.38f, 0.08f) : FLinearColor(0.22f, 0.22f, 0.22f);
	FButtonStyle NewStyle;
	NewStyle.SetNormal(FSlateColorBrush(Base));
	NewStyle.SetHovered(FSlateColorBrush(Hover));
	NewStyle.SetPressed(FSlateColorBrush(Hover));
	NewStyle.SetDisabled(FSlateColorBrush(FLinearColor(0.04f, 0.04f, 0.04f)));
	NewStyle.SetNormalPadding(FMargin(4.f, 5.f));
	NewStyle.SetPressedPadding(FMargin(4.f, 5.f));
	SetStyle(NewStyle);
}

void UWRChoiceButton::HandleClicked()
{
	if (OnChosen)
	{
		OnChosen(Wagon, Platform);
	}
}
