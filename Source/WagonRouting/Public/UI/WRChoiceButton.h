#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "WRChoiceButton.generated.h"

/** Bouton plat gris, orange quand il est choisi, qui sait à quel wagon et à quel quai il correspond. */
UCLASS()
class WAGONROUTING_API UWRChoiceButton : public UButton
{
	GENERATED_BODY()

public:
	void Setup(int32 InWagon, int32 InPlatform, TFunction<void(int32, int32)> InOnChosen);
	void SetSelected(bool bSelected);

	int32 GetWagon() const { return Wagon; }
	int32 GetPlatform() const { return Platform; }

private:
	UFUNCTION()
	void HandleClicked();

	int32 Wagon = 0;
	int32 Platform = 0;
	TFunction<void(int32, int32)> OnChosen;
};
