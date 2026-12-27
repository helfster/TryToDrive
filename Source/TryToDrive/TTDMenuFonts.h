// TTDMenuFonts.h
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TTDMenuFonts.generated.h"

class ULocalPlayer;
class UWidget;
class UUserWidget;
class UFont;

UCLASS()
class TRYTODRIVE_API UTTDMenuFonts : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

private:
    void HandleWidgetAdded(UWidget* Widget, ULocalPlayer* Player);
    UFont* GetOrCreateArabicFont(const UFont* Base);

    UPROPERTY(Transient)
    TObjectPtr<UFont> ArabicFontCopy = nullptr;

    TWeakObjectPtr<class UGameViewportSubsystem> ViewportSubsystem;
};
