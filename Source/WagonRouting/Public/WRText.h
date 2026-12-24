#pragma once

#include "CoreMinimal.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"

/** Textes montrés au joueur : en français si le jeu est en français, en anglais sinon. */
namespace WRText
{
	/** Lu à chaque appel : le joueur peut changer de langue sans relancer le jeu. */
	inline bool IsFrench()
	{
		return FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("fr");
	}

	inline const TCHAR* Pick(const TCHAR* English, const TCHAR* French)
	{
		return IsFrench() ? French : English;
	}

	/** Le français met une espace avant les deux-points. */
	inline const TCHAR* Colon()
	{
		return Pick(TEXT(": "), TEXT(" : "));
	}
}
