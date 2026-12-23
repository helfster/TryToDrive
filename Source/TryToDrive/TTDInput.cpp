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
static bool TTDThrottle(APlayerController *PC)
{
    if (!PC)
        return false;
    UEnhancedPlayerInput *EPI = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
    if (!EPI)
        return false;
    static const TCHAR *Paths[] = {TEXT("/Game/content0/scripts/input/actions/ia_throttle.ia_throttle"),
                                   TEXT("/Game/content0/scripts/input/actions/ia_throttle_Gamepad.ia_throttle_Gamepad"),
                                   TEXT("/Game/content0/scripts/input/actions/ia_throttle_FRA.ia_throttle_FRA")};
    for (const TCHAR *P : Paths)
    {
        UInputAction *IA = FindObject<UInputAction>(nullptr, P);
        if (IA && EPI->GetActionValue(IA).GetMagnitude() > 0.05f)
            return true;
    }
    return false;
}
void UTTDDiagnostics::CaptureInput()
{
    APlayerController *PC = W()->GetFirstPlayerController();
    if (!PC || !Bike.IsValid() || Bike->GetWorld() != W())
    {
        return;
    }

    const double NowT = Now();

    // Throttle edge detection
    const bool bPressed = TTDThrottle(PC);
    if (bPressed != PrevW)
    {
        PrevW = bPressed;
        Row(TEXT("input"), TEXT("throttle"), bPressed ? TEXT("1") : TEXT("0"));

        if (bPressed && !bArmThrottle)
        {
            bArmThrottle = true;
            ArmT = NowT;
            BaseSpeed = Bike->GetVelocity().Size();
        }
    }

    // Motion response estimate
    if (bArmThrottle)
    {
        const float CurSpeed = Bike->GetVelocity().Size();
        const double ElapsedS = NowT - ArmT;

        if (FMath::Abs(CurSpeed - BaseSpeed) > 5.0f)
        {
            Row(TEXT("response"), TEXT("motion_estimate_ms"), FString::SanitizeFloat(ElapsedS * 1000.0));
            bArmThrottle = false;
        }
        else if (ElapsedS >= 2.0)
        {
            Row(TEXT("response"), TEXT("motion_estimate_ms"), FString::SanitizeFloat(-1.0f));
            bArmThrottle = false;
        }
    }

    // Authority-side movement component sampling
    if (Bike->HasAuthority())
    {
        if (UChaosWheeledVehicleMovementComponent *Move =
                Bike->FindComponentByClass<UChaosWheeledVehicleMovementComponent>())
        {
            const float Th = Move->GetThrottleInput();
            if (FMath::Abs(Th - PrevTh) > 0.05f)
            {
                PrevTh = Th;
                Row(TEXT("IN_HOST"), TEXT("th"), FString::SanitizeFloat(Th));
            }

            const float Br = Move->GetBrakeInput();
            if (FMath::Abs(Br - PrevBr) > 0.05f)
            {
                PrevBr = Br;
                Row(TEXT("IN_HOST"), TEXT("br"), FString::SanitizeFloat(Br));
            }
        }
    }
}
