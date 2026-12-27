#include "TTDTeleportDebug.h"

#if TT_ENABLE_PRACTICE
#include "TTDChaosMode.h"
#include "EngineUtils.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PracticeTuning
{
constexpr int32 Step = 5;

static UChaosWheeledVehicleMovementComponent *Movement(AActor *Bike)
{
    if (!Bike || !Bike->HasAuthority())
        return nullptr;
    auto *Move = Bike->FindComponentByClass<UChaosWheeledVehicleMovementComponent>();
    if (!Move || !Move->IsPhysicsStateCreated() || !Move->bWheelFrictionEnabled || Move->Wheels.IsEmpty() ||
        Move->Wheels.Num() != Move->GetNumWheels())
        return nullptr;
    for (const auto &Wheel : Move->Wheels)
        if (!IsValid(Wheel.Get()))
            return nullptr;
    return Move;
}

// Reject partial input and integer overflow before passing a finite multiplier to Chaos.
static TOptional<int64> ParsePercent(const FString &Text)
{
    if (Text.IsEmpty())
        return {};
    int64 Result = 0;
    for (TCHAR Char : Text)
    {
        const int32 Digit = Char - '0';
        if (Digit < 0 || Digit > 9 || Result > (MAX_int64 - Digit) / 10)
            return {};
        Result = Result * 10 + Digit;
    }
    return Result;
}

static void ApplyRate(float &Rate, TOptional<float> &Base, int64 Percent)
{
    if (Percent == 100)
    {
        if (Base.IsSet())
        {
            Rate = Base.GetValue();
            Base.Reset();
        }
        return;
    }
    if (!Base.IsSet())
        Base = Rate;
    Rate = Base.GetValue() * (Percent / 100.f);
}
} // namespace PracticeTuning

int64 UPracticeWorld::FSetting::Adjusted(int32 Delta) const
{
    if (Delta == 0)
        return 100;
    if (Delta > 0 && Percent > MAX_int64 - Delta)
        return MAX_int64;
    return FMath::Max(Minimum, Percent + Delta);
}

void UPracticeWorld::SetPercent(FSetting &Setting, int64 Value)
{
    const int64 Next = FMath::Max(Value, Setting.Minimum);
    auto *Move = PracticeTuning::Movement(Bike.Get());
    if (Next == Setting.Percent || !Move)
        return;

    Setting.Percent = Next;
    ApplyTuning(*Move, &Setting);

    FTimerManager &Timers = GetWorld()->GetTimerManager();
    if (Grip.Percent == 100 && Throttle.Percent == 100 && Steering.Percent == 100)
        Timers.ClearTimer(TuningTimer);
    else if (!Timers.IsTimerActive(TuningTimer))
        Timers.SetTimer(TuningTimer, this, &UPracticeWorld::RefreshTuning, 0.25f, true);
}

void UPracticeWorld::RestoreInputRates()
{
    if (auto *Move = TunedMovement.Get())
    {
        PracticeTuning::ApplyRate(Move->ThrottleInputRate.RiseRate, BaseThrottleRate, 100);
        PracticeTuning::ApplyRate(Move->SteeringInputRate.RiseRate, BaseSteeringRate, 100);
    }
    BaseThrottleRate.Reset();
    BaseSteeringRate.Reset();
    TunedMovement.Reset();
}

void UPracticeWorld::RefreshTuning()
{
    // ResetVehicle recreates the wheels even when the movement component survives.
    auto *Move = PracticeTuning::Movement(Bike.Get());
    if (Move && TunedWheel.Get() != Move->Wheels[0].Get())
        ApplyTuning(*Move, nullptr);
}

void UPracticeWorld::ApplyTuning(UChaosWheeledVehicleMovementComponent &Move, const FSetting *Changed)
{
    const bool bNewBike = TunedMovement.Get() != &Move;
    if (bNewBike)
    {
        RestoreInputRates();
        TunedMovement = &Move;
    }

    // Only the ramp up changes. Release, maximum input and steering curve stay stock.
    if (bNewBike || Changed == &Throttle)
        PracticeTuning::ApplyRate(Move.ThrottleInputRate.RiseRate, BaseThrottleRate, Throttle.Percent);
    if (bNewBike || Changed == &Steering)
        PracticeTuning::ApplyRate(Move.SteeringInputRate.RiseRate, BaseSteeringRate, Steering.Percent);

    const bool bNewWheels = TunedWheel.Get() != Move.Wheels[0].Get();
    TunedWheel = Move.Wheels[0].Get();
    if (Changed != &Grip && !(bNewWheels && Grip.Percent != 100))
        return;

    // The setter changes only the simulation. Each wheel retains its original multiplier.
    for (int32 Index = 0; Index < Move.Wheels.Num(); ++Index)
    {
        const float Base = Move.Wheels[Index]->FrictionForceMultiplier;
        Move.SetWheelFrictionMultiplier(Index, Base * (Grip.Percent / 100.f));
    }
}

void UPracticeWorld::StopRepeat()
{
    if (UWorld *World = GetWorld())
        World->GetTimerManager().ClearTimer(RepeatTimer);
}

TSharedRef<SWidget> UPracticeWorld::TuningRow(FSetting &Setting, const TCHAR *Tag, const TCHAR *Title, const TCHAR *Hint)
{
    TWeakObjectPtr<UPracticeWorld> Weak = this;
    auto Button = [Weak, &Setting, Tag](const TCHAR *Suffix, const TCHAR *Label, int32 Delta)
    {
        auto Stop = [Weak]() {
            if (auto *Owner = Weak.Get())
                Owner->StopRepeat();
        };
        return SNew(SButton)
            .Tag(FName(FString(Tag) + Suffix))
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            .ContentPadding(FMargin(5, 5))
            .IsEnabled_Lambda([Weak, &Setting, Delta]() {
                return Weak.IsValid() && Setting.Adjusted(Delta) != Setting.Percent;
            })
            .OnPressed_Lambda([Weak, &Setting, Delta]() {
                auto *Owner = Weak.Get();
                if (!Owner)
                    return;
                Owner->StopRepeat();
                Owner->bRepeated = false;
                if (Delta == 0)
                    return;

                auto Repeat = FTimerDelegate::CreateWeakLambda(Owner, [Owner, &Setting, Delta]() {
                    Owner->bRepeated = true;
                    const int64 Previous = Setting.Percent;
                    Owner->SetPercent(Setting, Setting.Adjusted(Delta));
                    if (Setting.Percent == Previous || Setting.Adjusted(Delta) == Setting.Percent)
                        Owner->StopRepeat();
                });
                Owner->GetWorld()->GetTimerManager().SetTimer(Owner->RepeatTimer, Repeat, 0.045f, true, 0.3f);
            })
            .OnReleased_Lambda(Stop)
            .OnUnhovered_Lambda(Stop)
            .OnClicked_Lambda([Weak, &Setting, Delta]() {
                // Slate sends a click after release. A held button already applied its steps.
                if (auto *Owner = Weak.Get())
                {
                    if (!Owner->bRepeated || Delta == 0)
                        Owner->SetPercent(Setting, Setting.Adjusted(Delta));
                    Owner->bRepeated = false;
                }
                return FReply::Handled();
            })
            [SNew(STextBlock).Text(FText::FromString(Label))];
    };

    // clang-format off
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(Title)).ColorAndOpacity(FLinearColor::White)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
            ]
            + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Reset"), TEXT("Сброс"), 0)]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 7)
        [
            SNew(STextBlock).Text(FText::FromString(Hint))
            .ColorAndOpacity(FLinearColor(0.65f, 0.71f, 0.79f))
        ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Minus"), TEXT("−"), -PracticeTuning::Step)]
            + SHorizontalBox::Slot().FillWidth(1).Padding(5, 0)
            [
                SNew(SEditableTextBox).Tag(FName(FString(Tag) + TEXT("Value")))
                .Justification(ETextJustify::Center)
                .SelectAllTextWhenFocused(true)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
                .ToolTipText_Lambda([Weak, &Setting]() {
                    return Weak.IsValid() ? FText::FromString(LexToString(Setting.Percent) + TEXT("%")) : FText::GetEmpty();
                })
                .Text_Lambda([Weak, &Setting]() {
                    return Weak.IsValid() ? FText::FromString(LexToString(Setting.Percent)) : FText::GetEmpty();
                })
                .OnTextCommitted_Lambda([Weak, &Setting](const FText &Text, ETextCommit::Type Reason) {
                    if (auto *Owner = Weak.Get(); Owner && Reason != ETextCommit::OnCleared)
                    {
                        const auto Parsed = PracticeTuning::ParsePercent(Text.ToString().TrimStartAndEnd());
                        if (Parsed.IsSet())
                            Owner->SetPercent(Setting, Parsed.GetValue());
                    }
                })
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
            [
                SNew(STextBlock).Text(FText::FromString(TEXT("%"))).ColorAndOpacity(FLinearColor::White)
            ]
            + SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Plus"), TEXT("+"), PracticeTuning::Step)]
        ];
    // clang-format on
}

TSharedRef<SWidget> UPracticeWorld::WithTuningPanel(TSharedRef<SWidget> TeleportMenu)
{
    bRepeated = false;
    TWeakObjectPtr<UPracticeWorld> Weak = this;
    // clang-format off
    TSharedRef<SWidget> Panel = SNew(SBox).WidthOverride(222)
    [
        SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.018f, 0.021f, 0.028f, 0.96f))
        .Padding(12)
        .IsEnabled_Lambda([Weak]() { return Weak.IsValid() && PracticeTuning::Movement(Weak->Bike.Get()); })
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [TuningRow(Grip, TEXT("Grip"), TEXT("Сцепление"), TEXT("Трение обоих колёс"))]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 18)
            [TuningRow(Throttle, TEXT("Throttle"), TEXT("Газ"), TEXT("Скорость набора газа"))]
            + SVerticalBox::Slot().AutoHeight()
            [TuningRow(Steering, TEXT("Steering"), TEXT("Руль"), TEXT("Скорость поворота руля"))]
        ]
    ];

    TSharedPtr<SWidget> Effects;
    for (TActorIterator<ATTDChaosManager> It(GetWorld()); It; ++It)
    {
        Effects = It->MakePracticePanel();
        break;
    }

    // Keep teleport centered, scaling each side independently on narrow screens.
    return SNew(SOverlay)
        + SOverlay::Slot()[TeleportMenu]
        + SOverlay::Slot()
        [
            SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
            + SHorizontalBox::Slot().FillWidth(1)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                .HAlign(HAlign_Right).VAlign(VAlign_Center)[Effects.IsValid() ? Effects.ToSharedRef() : SNullWidget::NullWidget]
            ]
            + SHorizontalBox::Slot().AutoWidth()[SNew(SSpacer).Size(FVector2D(330 + 2 * 16, 1))]
            + SHorizontalBox::Slot().FillWidth(1)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                .HAlign(HAlign_Left).VAlign(VAlign_Center)[Panel]
            ]
        ];
    // clang-format on
}
#endif
