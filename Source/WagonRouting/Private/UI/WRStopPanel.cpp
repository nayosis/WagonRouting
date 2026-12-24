#include "UI/WRStopPanel.h"

#include "UI/WRChoiceButton.h"
#include "WagonRoutingModule.h"
#include "WRRemoteCallObject.h"
#include "WRText.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Engine/World.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadVehicle.h"
#include "FGTrain.h"
#include "FGTrainStationIdentifier.h"
#include "Resources/FGItemDescriptor.h"
#include "TimerManager.h"
#include "UI/FGInteractWidget.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr float PollInterval = 0.25f;
	constexpr double AnswerTimeout = 3.0;
	constexpr float WagonColumnWidth = 190.f;
	constexpr float ButtonWidth = 84.f;
	constexpr float ButtonGap = 4.f;
	/** Environ quatre wagons visibles ; au-delà, la liste défile. */
	constexpr float MaxRowsHeight = 210.f;

	/** Valeur de quai du bouton « Tout en auto », qui ne concerne pas un wagon. */
	constexpr int32 ResetWagon = 0;

	const FLinearColor TextColor(0.85f, 0.85f, 0.85f);
	const FLinearColor DetailColor(0.45f, 0.45f, 0.45f);

	FText Tr(const TCHAR* English, const TCHAR* French)
	{
		return FText::FromString(WRText::Pick(English, French));
	}

	/** Les fenêtres du jeu sont des Blueprints : leurs variables ne se lisent en C++ que par leur nom. */
	UObject* ReadObject(const UObject* Owner, FName Name)
	{
		const FObjectPropertyBase* Property = Owner ? FindFProperty<FObjectPropertyBase>(Owner->GetClass(), Name) : nullptr;
		return Property ? Property->GetObjectPropertyValue_InContainer(Owner) : nullptr;
	}

	AFGTrain* ReadTrain(const UObject* Owner)
	{
		return Cast<AFGTrain>(ReadObject(Owner, TEXT("mTrain")));
	}
}

TSharedRef<SWidget> UWRStopPanel::RebuildWidget()
{
	BuildTree();
	return Super::RebuildWidget();
}

void UWRStopPanel::BuildTree()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (WidgetTree->RootWidget)
	{
		return;
	}

	// Même police que le reste de la fenêtre.
	Font = GetDefault<UTextBlock>()->GetFont();
	if (const UUserWidget* Window = GetTypedOuter<UUserWidget>(); Window && Window->WidgetTree)
	{
		bool bFound = false;
		Window->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const UTextBlock* Text = Cast<UTextBlock>(Widget);
			if (Text && !bFound)
			{
				Font = Text->GetFont();
				bFound = true;
			}
		});
	}

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Root;

	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Title = MakeText(Tr(TEXT("Freight cars at this stop"), TEXT("Wagons à cet arrêt")), 13, TextColor);
	UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Center);
	ResetButton = MakeButton(ResetWagon, FWRStopInfo::WRAuto, Tr(TEXT("All auto"), TEXT("Tout en auto")), FText::GetEmpty());
	Header->AddChildToHorizontalBox(ResetButton);
	Root->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.f, 12.f, 0.f, 6.f));

	USizeBox* Limit = WidgetTree->ConstructWidget<USizeBox>();
	Limit->SetMaxDesiredHeight(MaxRowsHeight);
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(Rows);
	Limit->AddChild(Scroll);
	Root->AddChildToVerticalBox(Limit);

	Summary = MakeText(FText::GetEmpty(), 11, TextColor);
	Summary->SetAutoWrapText(true);
	Root->AddChildToVerticalBox(Summary)->SetPadding(FMargin(0.f, 6.f, 0.f, 6.f));
}

UTextBlock* UWRStopPanel::MakeText(const FText& Text, int32 Size, const FLinearColor& Color)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo SizedFont = Font;
	SizedFont.Size = static_cast<float>(Size);
	Block->SetFont(SizedFont);
	Block->SetColorAndOpacity(FSlateColor(Color));
	Block->SetText(Text);
	return Block;
}

UWRChoiceButton* UWRStopPanel::MakeButton(int32 Wagon, int32 Platform, const FText& Label, const FText& Detail)
{
	UWRChoiceButton* Button = WidgetTree->ConstructWidget<UWRChoiceButton>();
	TWeakObjectPtr<UWRStopPanel> WeakThis = this;
	Button->Setup(Wagon, Platform, [WeakThis](int32 ChosenWagon, int32 ChosenPlatform)
	{
		if (UWRStopPanel* Panel = WeakThis.Get())
		{
			Panel->HandleChosen(ChosenWagon, ChosenPlatform);
		}
	});

	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Lines->AddChildToVerticalBox(MakeText(Label, 11, FLinearColor::White))->SetHorizontalAlignment(HAlign_Center);
	if (!Detail.IsEmpty())
	{
		Lines->AddChildToVerticalBox(MakeText(Detail, 8, TextColor))->SetHorizontalAlignment(HAlign_Center);
	}
	Button->AddChild(Lines);
	return Button;
}

void UWRStopPanel::NativeConstruct()
{
	Super::NativeConstruct();
	ShownTrain.Reset();
	ShownStation.Reset();
	Current = FWRStopInfo();
	RebuildRows();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PollTimer, FTimerDelegate::CreateUObject(this, &UWRStopPanel::Poll), PollInterval, true, 0.f);
	}
}

void UWRStopPanel::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PollTimer);
	}
	ListenTo(nullptr);
	Super::NativeDestruct();
}

void UWRStopPanel::ListenTo(UWRRemoteCallObject* NewRemote)
{
	if (UWRRemoteCallObject* Old = Remote.Get())
	{
		Old->OnStopInfoReceived.Remove(RemoteHandle);
	}
	Remote = NewRemote;
	RemoteHandle.Reset();
	if (NewRemote)
	{
		RemoteHandle = NewRemote->OnStopInfoReceived.AddUObject(this, &UWRStopPanel::HandleStopInfo);
	}
}

AFGTrainStationIdentifier* UWRStopPanel::FindStation() const
{
	const UObject* Entry = ReadObject(GetTypedOuter<UUserWidget>(), TEXT("mStationWidget"));
	const FProperty* Property = Entry ? FindFProperty<FProperty>(Entry->GetClass(), TEXT("mStation")) : nullptr;
	if (const FStructProperty* AsStop = CastField<FStructProperty>(Property))
	{
		return AsStop->Struct == FTimeTableStop::StaticStruct() ? AsStop->ContainerPtrToValuePtr<FTimeTableStop>(Entry)->Station.Get() : nullptr;
	}
	return Cast<AFGTrainStationIdentifier>(ReadObject(Entry, TEXT("mStation")));
}

AFGTrain* UWRStopPanel::FindTrain() const
{
	// L'éditeur d'horaire ouvert connaît le train. Il n'est pas forcément notre parent : on le cherche parmi les fenêtres affichées.
	AFGTrain* FromMenu = nullptr;
	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* Widget = *It;
		if (Widget->IsTemplate() || Widget->GetWorld() != GetWorld() || !Widget->GetCachedWidget().IsValid())
		{
			continue;
		}
		if (Widget->GetClass()->GetName() == TEXT("BPW_Train_TimeTable_Setup_C"))
		{
			if (AFGTrain* Train = ReadTrain(Widget))
			{
				return Train;
			}
		}
		else if (const UFGInteractWidget* Menu = Cast<UFGInteractWidget>(Widget); Menu && !FromMenu)
		{
			FromMenu = ReadTrain(Menu);
			if (const AFGRailroadVehicle* Vehicle = Cast<AFGRailroadVehicle>(Menu->mInteractObject); Vehicle && !FromMenu)
			{
				FromMenu = Vehicle->GetTrain();
			}
		}
	}
	return FromMenu;
}

void UWRStopPanel::Poll()
{
	AFGTrainStationIdentifier* Station = FindStation();
	if (Station != ShownStation.Get() || !ShownTrain.IsValid())
	{
		AFGTrain* Train = Station ? FindTrain() : nullptr;
		ShownStation = Station;
		ShownTrain = Train;
		Current = FWRStopInfo();
		RebuildRows();
		if (!Train)
		{
			Summary->SetText(Tr(TEXT("Could not find the train or station for this stop."), TEXT("Train ou gare introuvable pour cet arrêt.")));
			return;
		}

		UWRRemoteCallObject* NewRemote = UWRRemoteCallObject::GetLocal(this);
		ListenTo(NewRemote);
		RequestTime = FPlatformTime::Seconds();
		if (!NewRemote)
		{
			Summary->SetText(Tr(TEXT("The server does not have the Wagon Routing mod."), TEXT("Le serveur n'a pas le mod Wagon Routing.")));
			return;
		}
		Summary->SetText(Tr(TEXT("Reading freight cars and platforms…"), TEXT("Lecture des wagons et des quais…")));
		UE_LOG(LogWagonRouting, Log, TEXT("Interface ouverte : %s à %s"), *Train->GetTrainName().ToString(), *Station->GetStationName().ToString());
		NewRemote->Server_RequestStopInfo(Train, Station);
		return;
	}

	if (Remote.IsValid() && !Current.Train && FPlatformTime::Seconds() - RequestTime > AnswerTimeout)
	{
		Summary->SetText(Tr(TEXT("No answer from the server for this stop."), TEXT("Pas de réponse du serveur pour cet arrêt.")));
	}
}

void UWRStopPanel::HandleStopInfo(const FWRStopInfo& Info)
{
	if (!Info.Train || Info.Train != ShownTrain.Get() || Info.Station != ShownStation.Get())
	{
		return; // Réponse pour un arrêt qu'on n'affiche plus.
	}
	bool bSameLayout = Current.Train && Current.Wagons.Num() == Info.Wagons.Num() && Current.Platforms == Info.Platforms;
	for (int32 Index = 0; bSameLayout && Index < Info.Wagons.Num(); ++Index)
	{
		bSameLayout = Current.Wagons[Index].BlockedPlatforms == Info.Wagons[Index].BlockedPlatforms;
	}
	Current = Info;
	if (bSameLayout)
	{
		RefreshSelection(); // On garde les boutons : le clic en cours vient peut-être de l'un d'eux.
	}
	else
	{
		RebuildRows();
	}
}

void UWRStopPanel::HandleChosen(int32 Wagon, int32 Platform)
{
	UWRRemoteCallObject* Server = Remote.Get();
	AFGTrain* Train = ShownTrain.Get();
	AFGTrainStationIdentifier* Station = ShownStation.Get();
	if (!Server || !Train || !Station)
	{
		return;
	}
	if (Wagon == ResetWagon)
	{
		Server->Server_ClearRules(Train, Station);
	}
	else
	{
		Server->Server_SetRule(Train, Station, Wagon, Platform);
	}
}

void UWRStopPanel::RebuildRows()
{
	Rows->ClearChildren();
	Choices.Reset();
	const bool bHasWagons = Current.Wagons.Num() > 0;
	ResetButton->SetIsEnabled(bHasWagons);

	for (int32 Index = 0; Index < Current.Wagons.Num(); ++Index)
	{
		const FWRWagonInfo& Wagon = Current.Wagons[Index];
		const int32 Number = Index + 1;

		FString Contents = WRText::Pick(TEXT("Empty"), TEXT("Vide"));
		if (Wagon.Item)
		{
			const EResourceForm Form = UFGItemDescriptor::GetForm(Wagon.Item);
			const bool bFluid = Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
			Contents = FString::Printf(TEXT("%s%s%d%s%s"), *UFGItemDescriptor::GetItemName(Wagon.Item).ToString(), WRText::Colon(),
				bFluid ? Wagon.Amount / 1000 : Wagon.Amount, bFluid ? TEXT(" m³") : TEXT(""), Wagon.bMixed ? WRText::Pick(TEXT(" + others"), TEXT(" + autres")) : TEXT(""));
		}

		UVerticalBox* Labels = WidgetTree->ConstructWidget<UVerticalBox>();
		Labels->AddChildToVerticalBox(MakeText(FText::FromString(FString::Printf(TEXT("%s %d"), WRText::Pick(TEXT("Car"), TEXT("Wagon")), Number)), 11, TextColor));
		UTextBlock* ContentsText = MakeText(FText::FromString(Contents), 9, DetailColor);
		ContentsText->SetAutoWrapText(true);
		Labels->AddChildToVerticalBox(ContentsText);
		USizeBox* LabelColumn = WidgetTree->ConstructWidget<USizeBox>();
		LabelColumn->SetWidthOverride(WagonColumnWidth);
		LabelColumn->AddChild(Labels);

		UWrapBox* Buttons = WidgetTree->ConstructWidget<UWrapBox>();
		Buttons->SetInnerSlotPadding(FVector2D(ButtonGap, ButtonGap));
		auto AddChoice = [&](int32 Platform, const FText& Label, const FText& Detail, bool bEnabled)
		{
			UWRChoiceButton* Button = MakeButton(Number, Platform, Label, Detail);
			Button->SetIsEnabled(bEnabled);
			USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
			Box->SetWidthOverride(ButtonWidth);
			Box->AddChild(Button);
			Buttons->AddChild(Box);
			Choices.Add(Button);
		};
		AddChoice(FWRStopInfo::WRAuto, Tr(TEXT("Auto"), TEXT("Auto")), Tr(TEXT("alongside"), TEXT("en face")), true);
		for (int32 P = 0; P < Current.Platforms.Num(); ++P)
		{
			const EWRPlatformKind Kind = Current.Platforms[P];
			const bool bBlocked = Wagon.BlockedPlatforms.Contains(P + 1);
			const TCHAR* Detail = bBlocked ? TEXT("incompatible")
				: Kind == EWRPlatformKind::Load ? WRText::Pick(TEXT("loads"), TEXT("charge"))
				: Kind == EWRPlatformKind::Unload ? WRText::Pick(TEXT("unloads"), TEXT("décharge"))
				: WRText::Pick(TEXT("empty"), TEXT("vide"));
			AddChoice(P + 1, FText::FromString(FString::Printf(TEXT("%s %d"), WRText::Pick(TEXT("Platf."), TEXT("Quai")), P + 1)), FText::FromString(Detail), Kind != EWRPlatformKind::Empty && !bBlocked);
		}
		AddChoice(0, Tr(TEXT("None"), TEXT("Aucun")), Tr(TEXT("skipped"), TEXT("ignoré")), true);

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(LabelColumn)->SetVerticalAlignment(VAlign_Center);
		Row->AddChildToHorizontalBox(Buttons)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Rows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 3.f));
	}

	if (Current.Train)
	{
		RefreshSelection();
	}
}

void UWRStopPanel::RefreshSelection()
{
	for (UWRChoiceButton* Button : Choices)
	{
		const int32 Index = Button->GetWagon() - 1;
		Button->SetSelected(Current.Wagons.IsValidIndex(Index) && Current.Wagons[Index].Rule == Button->GetPlatform());
	}
	Summary->SetText(DescribePlan());
}

FText UWRStopPanel::DescribePlan() const
{
	if (Current.Wagons.Num() == 0)
	{
		return Tr(TEXT("This train has no freight cars."), TEXT("Ce train n'a pas de wagon de fret."));
	}

	TArray<FString> Lines;
	TArray<TArray<FString>> Queues;
	Queues.SetNum(Current.Platforms.Num());
	TArray<FString> Ignored;
	TArray<FString> Missing;
	TArray<FString> Blocked;
	for (int32 Index = 0; Index < Current.Wagons.Num(); ++Index)
	{
		const FWRWagonInfo& Wagon = Current.Wagons[Index];
		const bool bAuto = Wagon.Rule == FWRStopInfo::WRAuto;
		const int32 Platform = bAuto ? Wagon.AutoPlatform : Wagon.Rule;
		const FString Number = FString::FromInt(Index + 1);
		if (Platform == 0)
		{
			Ignored.Add(Number);
		}
		else if (!Queues.IsValidIndex(Platform - 1) || Current.Platforms[Platform - 1] == EWRPlatformKind::Empty)
		{
			Missing.Add(Number); // La gare a changé depuis que la règle a été posée.
		}
		else if (Wagon.BlockedPlatforms.Contains(Platform))
		{
			Blocked.Add(Number); // Le wagon a changé de contenu depuis que la règle a été posée.
		}
		else
		{
			Queues[Platform - 1].Add(FString::Printf(TEXT("%s %s%s"), WRText::Pick(TEXT("car"), TEXT("wagon")), *Number, bAuto ? TEXT(" (auto)") : TEXT("")));
		}
	}
	for (int32 P = 0; P < Queues.Num(); ++P)
	{
		if (Queues[P].Num() > 0)
		{
			Lines.Add(FString::Printf(TEXT("%s %d%s%s"), WRText::Pick(TEXT("Platform"), TEXT("Quai")), P + 1, WRText::Colon(),
				*FString::Join(Queues[P], WRText::Pick(TEXT(", then "), TEXT(", puis ")))));
		}
	}
	if (Ignored.Num() > 0)
	{
		Lines.Add(FString(WRText::Pick(TEXT("Not served: car "), TEXT("Non servis : wagon "))) + FString::Join(Ignored, TEXT(", ")));
	}
	if (Missing.Num() > 0)
	{
		Lines.Add(FString(WRText::Pick(TEXT("Warning, missing or non-freight platform: car "), TEXT("Attention, quai absent ou sans fret : wagon "))) + FString::Join(Missing, TEXT(", ")));
	}
	if (Blocked.Num() > 0)
	{
		Lines.Add(FString(WRText::Pick(TEXT("Warning, solid / fluid platform mismatch, not served: car "), TEXT("Attention, quai solide / fluide incompatible, non servi : wagon "))) + FString::Join(Blocked, TEXT(", ")));
	}
	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}
