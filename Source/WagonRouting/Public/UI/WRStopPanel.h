#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "WRStopInfo.h"
#include "WRStopPanel.generated.h"

class UTextBlock;
class UVerticalBox;
class UWRChoiceButton;
class UWRRemoteCallObject;

/**
 * Section « Wagons à cet arrêt », ajoutée sous les réglages d'arrêt du jeu.
 * Une ligne par wagon, un bouton par quai. Un clic est appliqué tout de suite par le serveur.
 */
UCLASS()
class WAGONROUTING_API UWRStopPanel : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BuildTree();

	/** Suit l'arrêt affiché : le jeu réutilise la même fenêtre pour tous les arrêts. */
	void Poll();

	void HandleStopInfo(const FWRStopInfo& Info);
	void HandleChosen(int32 Wagon, int32 Platform);

	void RebuildRows();
	void RefreshSelection();
	FText DescribePlan() const;

	AFGTrain* FindTrain() const;
	AFGTrainStationIdentifier* FindStation() const;
	void ListenTo(UWRRemoteCallObject* NewRemote);

	UTextBlock* MakeText(const FText& Text, int32 Size, const FLinearColor& Color);
	UWRChoiceButton* MakeButton(int32 Wagon, int32 Platform, const FText& Label, const FText& Detail);

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Title;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Rows;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Summary;

	UPROPERTY(Transient)
	TObjectPtr<UWRChoiceButton> ResetButton;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWRChoiceButton>> Choices;

	/** Dernier état reçu du serveur ; Train et Station vides tant que rien n'est arrivé. */
	UPROPERTY(Transient)
	FWRStopInfo Current;

	TWeakObjectPtr<AFGTrain> ShownTrain;
	TWeakObjectPtr<AFGTrainStationIdentifier> ShownStation;
	TWeakObjectPtr<UWRRemoteCallObject> Remote;
	FDelegateHandle RemoteHandle;
	FTimerHandle PollTimer;
	FSlateFontInfo Font;
	double RequestTime = 0.0;
};
