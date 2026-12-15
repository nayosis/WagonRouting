#include "WRGameWorldModule.h"

#include "WRChatCommand.h"
#include "WRRuleSubsystem.h"

UWRGameWorldModule::UWRGameWorldModule()
{
	ModSubsystems.Add(AWRRuleSubsystem::StaticClass());
	mChatCommands.Add(AWRChatCommand::StaticClass());
}
