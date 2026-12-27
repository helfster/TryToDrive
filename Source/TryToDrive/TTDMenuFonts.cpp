#include "TTDMenuFonts.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

void UTTDMenuFonts::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (UGameViewportSubsystem* VP = UGameViewportSubsystem::Get())
    {
        ViewportSubsystem = VP;
        VP->OnWidgetAdded.AddUObject(this, &UTTDMenuFonts::HandleWidgetAdded);
    }
}

void UTTDMenuFonts::Deinitialize()
{
    if (UGameViewportSubsystem* VP = ViewportSubsystem.Get())
    {
        VP->OnWidgetAdded.RemoveAll(this);
    }
    ViewportSubsystem.Reset();
    Super::Deinitialize();
}

UFont* UTTDMenuFonts::GetOrCreateArabicFont(const UFont* Base)
{
    if (!Base) return nullptr;
    if (ArabicFontCopy) return ArabicFontCopy;

    // Only clone within the game instance (this as outer) to preserve the original Roboto Latin typeface.
    const TSharedRef<const FCompositeFont> Default = FCoreStyle::GetDefaultFont();
    const FCompositeSubFont* Arabic = Default->SubTypefaces.FindByPredicate(
        [](const FCompositeSubFont& Sub)
        {
            return Sub.CharacterRanges.ContainsByPredicate(
                [](const FInt32Range& R)
                {
                    return R.Contains(0x0627);
                });
        });
    if (!Arabic) return nullptr;

    UFont* Copy = DuplicateObject<UFont>(Base, this);
    if (!Copy) return nullptr;
    Copy->SetFlags(RF_Transient);
    Copy->ClearFlags(RF_Public | RF_Standalone);
    FCompositeSubFont ArabicOnly = *Arabic;
    ArabicOnly.CharacterRanges = {
        FInt32Range::Inclusive(0x0600, 0x06ff),
        FInt32Range::Inclusive(0x0750, 0x077f),
        FInt32Range::Inclusive(0x08a0, 0x08ff),
        FInt32Range::Inclusive(0xfb50, 0xfdff),
        FInt32Range::Inclusive(0xfe70, 0xfeff)
    };
    Copy->GetMutableInternalCompositeFont().SubTypefaces.Insert(MoveTemp(ArabicOnly), 0);
    ArabicFontCopy = Copy;
    return Copy;
}

void UTTDMenuFonts::HandleWidgetAdded(UWidget* Widget, ULocalPlayer* Player)
{
    UUserWidget* UserWidget = Cast<UUserWidget>(Widget);
    if (!UserWidget || !UserWidget->WidgetTree) return;
    UWorld* World = Widget->GetWorld();
    if (!World || World->GetGameInstance() != GetGameInstance()) return;
    if (World->IsNetMode(NM_DedicatedServer)) return;

    UserWidget->WidgetTree->ForEachWidgetAndDescendants([this](UWidget* W)
    {
        UTextBlock* Text = Cast<UTextBlock>(W);
        if (!Text) return;
        const FSlateFontInfo Info = Text->GetFont();
        const UFont* Base = Cast<UFont>(Info.FontObject.Get());
        if (!Base) return;
        if (Base->GetPathName() != TEXT("/Engine/EngineFonts/Roboto.Roboto")) return;

        UFont* NewFont = GetOrCreateArabicFont(Base);
        if (!NewFont) return;

        FSlateFontInfo NewInfo = Info;
        NewInfo.FontObject = NewFont;
        Text->SetFont(NewInfo);
    });
}
