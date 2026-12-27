#include "CoreMinimal.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "../FileOperationsLib.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "OnlineSubsystem.h"
#include "UnrealClient.h"

namespace
{
UUserWidget* FindLocalMainMenu(UWorld* World)
{
    for (TObjectIterator<UUserWidget> It; It; ++It)
    {
        if (It->GetClass()->GetFName() == TEXT("uw_menu_C") && It->GetWorld() == World && It->IsInViewport())
            return *It;
    }
    return nullptr;
}

// Run on mainMenu with -game -ExecCmds="ttd.TestLocalMenu". Exercise the actual AnyKey binding.
void TestLocalMenu(UWorld* World)
{
    if (!World || !World->IsGameWorld() || !UFileOperationsLib::IsLocalEditorSession()
        || !IOnlineSubsystem::Get() || IOnlineSubsystem::Get()->GetSubsystemName() != FName(TEXT("NULL")))
    {
        UE_LOG(LogTemp, Error, TEXT("TTDLocalMenu requires a local editor game with NULL OSS"));
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("TTDLocalMenu waiting for intro in %s"), *World->GetName());
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [WeakWorld = TWeakObjectPtr<UWorld>(World), Stage = 0, MainSince = -1.0,
         bFrame = FParse::Param(FCommandLine::Get(), TEXT("TTDMenuFrame")), bRequested = false](float) mutable
        {
            UWorld* W = WeakWorld.Get();
            if (!W) return false;
            if (W->GetTimeSeconds() < 14.f) return true;
            auto* PC = W->GetFirstPlayerController();
            auto* Viewport = W->GetGameViewport();
            UUserWidget* Menu = FindLocalMainMenu(W);
            UWidget* Start = Menu ? Menu->GetWidgetFromName(TEXT("canvas_Start")) : nullptr;
            UWidget* Main = Menu ? Menu->GetWidgetFromName(TEXT("canvas_Main")) : nullptr;
            if (W->GetTimeSeconds() > 32.f)
            {
                UE_LOG(LogTemp, Error, TEXT("TTDLocalMenu timeout stage=%d menu=%s start=%s main=%s"),
                    Stage, *GetNameSafe(Menu), *GetNameSafe(Start), *GetNameSafe(Main));
                return false;
            }
            if (!Viewport || !PC) return true;
            if ((Stage == 0 && Start && Start->GetVisibility() == ESlateVisibility::Visible) || Stage == 1)
            {
                PC->InputKey(FInputKeyEventArgs(Viewport->Viewport, FInputDeviceId::CreateFromInternalId(0),
                    EKeys::Enter, Stage == 0 ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
                ++Stage;
                UE_LOG(LogTemp, Display, TEXT("TTDLocalMenu Enter stage=%d menu=%s start=%s main=%s"),
                    Stage, *GetNameSafe(Menu), *GetNameSafe(Start), *GetNameSafe(Main));
            }
            if (Stage == 2 && Main && Start && Main->GetVisibility() == ESlateVisibility::Visible
                && Start->GetVisibility() == ESlateVisibility::Hidden)
            {
                const double Now = FPlatformTime::Seconds();
                if (MainSince < 0.0) MainSince = Now;
                if (Now - MainSince < 2.0) return true;
                if (bFrame && !bRequested)
                {
                    if (FScreenshotRequest::IsScreenshotRequested()) return true;
                    const auto Size = Main->GetCachedGeometry().GetLocalSize();
                    UE_LOG(LogTemp, Display, TEXT("TTDMenuFrame main=%.1fx%.1f opacity=%.3f parent=%.3f"),
                        Size.X, Size.Y, Main->GetRenderOpacity(), Menu->GetRenderOpacity());
                    const FString Filename = FPaths::Combine(FPaths::ProjectSavedDir(),
                        FString::Printf(TEXT("TTDMenu-%u.png"), FPlatformProcess::GetCurrentProcessId()));
                    FScreenshotRequest::RequestScreenshot(Filename, true, false, false, FIntRect(), true);
                    bRequested = true;
                }
                if (Menu->GetRenderOpacity() > 0.01f && Main->GetRenderOpacity() > 0.01f)
                {
                    UE_LOG(LogTemp, Display, TEXT("TTDLocalMenu PASS widget state only after Enter"));
                    return false;
                }
            }
            else
            {
                MainSince = -1.0;
            }
            return true;
        }), 0.1f);
}

FAutoConsoleCommandWithWorld LocalMenuTestCommand(TEXT("ttd.TestLocalMenu"),
    TEXT("Test the initial key and local menu in an editor game."), FConsoleCommandWithWorldDelegate::CreateStatic(TestLocalMenu));
}
#endif
