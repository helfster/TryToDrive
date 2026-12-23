#include "TTDDiagnostics.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Text/STextBlock.h"
#include "GameFramework/PlayerController.h"
void UTTDDiagnostics::TickInput()
{
    if (W()->GetFirstPlayerController() && W()->GetFirstPlayerController()->WasInputKeyJustPressed(EKeys::F8))
    {
        bPanel = !bPanel;
    }

    UGameViewportClient *V = W()->GetGameViewport();
    APlayerController *PC = W()->GetFirstPlayerController();

    if (!bPanel || !V || !PC || (PanelViewport.IsValid() && PanelViewport.Get() != V))
    {
        if (Panel.IsValid())
        {
            RemovePanel();
        }
        Panel.Reset();
        PanelViewport.Reset();
        PanelTime = 0.0;
        if (!bPanel)
        {
            return;
        }
    }

    if (!Panel.IsValid() && bPanel && V)
    {
        Panel = SNew(STextBlock)
                    .Margin(FMargin(15, 80, 0, 0))
                    .Visibility(EVisibility::HitTestInvisible)
                    .ColorAndOpacity(FSlateColor(FLinearColor::White))
                    .ShadowOffset(FVector2D(1.0f, 1.0f))
                    .ShadowColorAndOpacity(FLinearColor::Black);
        V->AddViewportWidgetContent(Panel.ToSharedRef(), 100);
        PanelViewport = V;
        PanelTime = 0.0;
    }

    const double Now = FPlatformTime::Seconds();
    if (!Panel.IsValid() || Now - PanelTime < 0.25)
    {
        return;
    }
    PanelTime = Now;

    auto NumOrNA = [](float Value, const TCHAR *Unit) -> FString {
        return Value < 0.0f ? FString(TEXT("n/a")) : FString::Printf(TEXT("%.0f%s"), Value, Unit);
    };
    auto NumOrNADec = [](float Value, const TCHAR *Unit) -> FString {
        return Value < 0.0f ? FString(TEXT("n/a")) : FString::Printf(TEXT("%.1f%s"), Value, Unit);
    };

    const FString CorrectionsStr =
        Corrections < 0 ? FString(TEXT("n/a")) : FString::Printf(TEXT("%d/min"), Corrections);

    const FString Text = FString::Printf(
        TEXT("Role: %s  Map: %s\nPing: %s  Jitter: %s  Loss: %s\nHost sample delta: %s  FPS: %s\nJumps: %s"), *Role,
        *Map, *NumOrNA(Ping, TEXT(" ms")), *NumOrNA(Jitter, TEXT(" ms")), *NumOrNADec(Loss, TEXT(" %")),
        *NumOrNA(BikeError, TEXT(" cm")), *NumOrNA(Fps, TEXT("")), *CorrectionsStr);

    Panel->SetText(FText::FromString(Text));
}
void UTTDDiagnostics::RemovePanel()
{
    if (Panel.IsValid())
    {
        if (UGameViewportClient *V = PanelViewport.Get())
            V->RemoveViewportWidgetContent(Panel.ToSharedRef());
    }
    Panel.Reset();
    PanelViewport.Reset();
}
