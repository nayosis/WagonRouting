#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogWagonRouting, Log, All);

class FWagonRoutingModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override;
	virtual bool IsGameModule() const override { return true; }
};
