#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Kismet/GameplayStatics.h"

#include "EnhancedPlayerInput.h"
#include "InputAction.h"
#include "UObject/SoftObjectPtr.h"

static bool TTDThrottle(APlayerController *PC)
{
    if (!PC)
        return false;
    UEnhancedPlayerInput *EPI = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
    if (!EPI)
        return false;
    // Resolve only actions already in memory. Soft references survive map changes without pinning assets.
    static const TSoftObjectPtr<UInputAction> Actions[] = {
        TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/content0/scripts/input/actions/ia_throttle.ia_throttle"))),
        TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/content0/scripts/input/actions/ia_throttle_Gamepad.ia_throttle_Gamepad"))),
        TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/content0/scripts/input/actions/ia_throttle_FRA.ia_throttle_FRA")))};
    for (const auto &Action : Actions)
    {
        const UInputAction *IA = Action.Get();
        if (IA && EPI->GetActionValue(IA).GetMagnitude() > 0.05f)
            return true;
    }
    return false;
}
void UTTDDiagnostics::CaptureInput()
{
    AActor *CurrentBike = Bike.Get();
    if (!CurrentBike || CurrentBike->GetWorld() != W())
        return;
    APlayerController *PC = W()->GetFirstPlayerController();
    if (!PC)
    {
        return;
    }

    const double NowT = Now();

    // Throttle edge detection
    const bool bPressed = TTDThrottle(PC);
    if (bPressed != PrevW)
    {
        PrevW = bPressed;
        Row(TEXT("input"), TEXT("throttle"), {bPressed ? 1.0 : 0.0});

        if (bPressed && !bArmThrottle)
        {
            bArmThrottle = true;
            ArmT = NowT;
            BaseSpeed = CurrentBike->GetVelocity().Size();
        }
    }

    // Motion response estimate
    if (bArmThrottle)
    {
        const float CurSpeed = CurrentBike->GetVelocity().Size();
        const double ElapsedS = NowT - ArmT;

        if (FMath::Abs(CurSpeed - BaseSpeed) > 5.0f)
        {
            Row(TEXT("response"), TEXT("motion_estimate_ms"), {ElapsedS * 1000.0});
            bArmThrottle = false;
        }
        else if (ElapsedS >= 2.0)
        {
            Row(TEXT("response"), TEXT("motion_estimate_ms"), {-1.0});
            bArmThrottle = false;
        }
    }

    // Authority-side movement component sampling
    if (CurrentBike->HasAuthority())
    {
        if (auto *Move = GetBikeMovement(CurrentBike))
        {
            const float Th = Move->GetThrottleInput();
            if (FMath::Abs(Th - PrevTh) > 0.05f)
            {
                PrevTh = Th;
                Row(TEXT("IN_HOST"), TEXT("th"), {Th});
            }

            const float Br = Move->GetBrakeInput();
            if (FMath::Abs(Br - PrevBr) > 0.05f)
            {
                PrevBr = Br;
                Row(TEXT("IN_HOST"), TEXT("br"), {Br});
            }
        }
    }
}
