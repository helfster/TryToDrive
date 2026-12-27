#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

class FTTDLocalEditorModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
#if WITH_EDITOR
        // Run before OnlineSubsystem loads, including UnrealEditor -game.
        // Keep the Steam settings used by cooked games untouched.
        if (!FParse::Param(FCommandLine::Get(), TEXT("NoSteam")))
        {
            FCommandLine::Append(TEXT(" -NoSteam"));
        }
#endif
    }
};

IMPLEMENT_MODULE(FTTDLocalEditorModule, TTDLocalEditor)
