#include "TTDMenuPointer.h"
#include "TTDMenuCall.h"
#include "TTDSound.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/OverlaySlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Rendering/DrawElements.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#if WITH_EDITOR
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Layout/WidgetPath.h"
#endif
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

namespace TTDMenu
{
#if WITH_EDITOR
static bool MouseTestEnabled()
{
    static const bool bEnabled = FParse::Param(FCommandLine::Get(),TEXT("TTDMouseTest"));
    return bEnabled;
}
#endif

bool Visible(UWidget* W)
{
    return IsValid(W) && W->GetIsEnabled() && W->IsVisible() && W->GetRenderOpacity() > .01f;
}

bool Hit(UWidget* W, FVector2D Point)
{
    if (!Visible(W) || !W->GetCachedGeometry().IsUnderLocation(Point)) return false;
    for (UWidget* P = W->GetParent(); P; P = P->GetParent())
        if (!Visible(P)) return false;
    return true;
}

// The arrow tip stays at (0,0). The rear wheel is outside the click point.
class SBikeCursor final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBikeCursor) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(35,38); }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(53,44,33));
        const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(255,244,204));
        const FLinearColor Amber = FLinearColor::FromSRGBColor(FColor(247,157,49));
        auto Line = [&](TArray<FVector2f> Points,FLinearColor Color,float Width)
        {
            FSlateDrawElement::MakeLines(Out,++Layer,G.ToPaintGeometry(),MoveTemp(Points),
                ESlateDrawEffect::None,Color,true,Width);
        };
        // Closed pointer with a warm enamel inset.
        Line({{2,2},{5,25},{12,17},{24,13},{2,2}},Ink,3.f);
        for (int32 I=0; I<10; ++I)
        {
            const float T = I/10.f;
            Line({{4+T,5+T*17},{20-9*T,13+T*3}},Paper,2.4f);
        }
        Line({{12,15},{23,26}},Ink,6);
        Line({{12,15},{23,26}},Amber,2.5);
        const FVector2f Hub(22,25);
        TArray<FVector2f> Rim;
        for (int32 I=0; I<=32; ++I)
        {
            const float A = I*UE_PI/16.f;
            Rim.Add(Hub + FVector2f(FMath::Cos(A),FMath::Sin(A))*8.5f);
        }
        Line({Hub-FVector2f(3,0),Hub+FVector2f(3,0)},Paper,15);
        for (int32 I=0; I<16; I+=4) Line({Rim[I],Rim[I+16]},Ink,1.3f);
        Line(Rim,Ink,5.f);
        Line(Rim,Amber,1.8f);
        Line({Hub-FVector2f(1,0),Hub+FVector2f(1,0)},Ink,4);
        return Layer;
    }
};

const FSlateBrush* HintBrush(TWeakObjectPtr<UWidget> Item)
{
    static const FLinearColor Edge = FLinearColor::FromSRGBColor(FColor(158,128,78));
    static const FSlateRoundedBoxBrush Normal(FLinearColor::FromSRGBColor(FColor(255,245,210)),9.f,Edge,1.8f);
    static const FSlateRoundedBoxBrush Hover(FLinearColor::FromSRGBColor(FColor(255,213,122)),9.f,Edge,2.f);
    static const FSlateRoundedBoxBrush Pressed(FLinearColor::FromSRGBColor(FColor(237,173,73)),9.f,Edge,2.f);
    auto& App = FSlateApplication::Get();
    if (!Hit(Item.Get(),App.GetCursorPos())) return &Normal;
    return App.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton) ? &Pressed : &Hover;
}

UWidget* Child(UObject* Root, FName Name)
{
    if (auto* W = Cast<UWidget>(Field(Root,Name))) return W;
    auto* User = Cast<UUserWidget>(Root);
    return User ? User->GetWidgetFromName(Name) : nullptr;
}

int32 Index(UObject* Object, FName Key)
{
    auto* Prop = Object ? FindFProperty<FIntProperty>(Object->GetClass(),Key) : nullptr;
    return Prop ? Prop->GetPropertyValue_InContainer(Object) : INDEX_NONE;
}

bool Run(UObject* W, FName Fn)
{
    auto* Function = W ? W->FindFunction(Fn) : nullptr;
    if (!Function || Function->NumParms != 0) return false;
    W->ProcessEvent(Function,nullptr);
    return true;
}

bool Pulse(UEnhancedInputLocalPlayerSubsystem* Sub, const UInputMappingContext* Map, FName Action, float Value)
{
    if (!Sub || !Map || !Sub->HasMappingContext(Map)) return false;
    for (const FEnhancedActionKeyMapping& M : Map->GetMappings())
    {
        if (M.Action && M.Action->GetFName() == Action)
        {
            // Lobby actions read X for QWERTY or Y for AZERTY.
            FInputActionValue Raw(FVector2D(Value,Value));
            Raw.ConvertToType(M.Action->ValueType);
            Sub->InjectInputForAction(M.Action,Raw,{},{});
            return true;
        }
    }
    return false;
}

bool Drag(USlider* Slider, FVector2D Point)
{
    if (!Visible(Slider)) return false;
    const auto& Geometry = Slider->GetCachedGeometry();
    const float Width = Geometry.GetLocalSize().X;
    if (Width <= 1.f) return false;
    const float X = float(Geometry.AbsoluteToLocal(Point).X);
    const float Alpha = X <= 1.f ? 0.f : (X >= Width-1.f ? 1.f : X/Width);
    const float Value = FMath::Lerp(Slider->GetMinValue(),Slider->GetMaxValue(),Alpha);
    if (FMath::IsNearlyEqual(Value,Slider->GetValue())) return false;
    Slider->SetValue(Value); // USlider already calls HandleOnValueChanged once.
    return true;
}

UUserWidget* RowAt(UPanelWidget* Panel, FVector2D Point)
{
    if (!Visible(Panel) || Panel->GetRenderOpacity() < .99f) return nullptr;
    for (int32 I=0; I<Panel->GetChildrenCount(); ++I)
    {
        auto* W = Cast<UUserWidget>(Panel->GetChildAt(I));
        if (Hit(W,Point) && W->GetRenderOpacity() >= .99f && W->FindFunction(TEXT("Press"))) return W;
    }
    return nullptr;
}

bool ReleasedOn(UWidget* Target,TWeakObjectPtr<UWidget>& Down)
{
    const bool bMatch = Target && Down.Get() == Target;
    Down.Reset();
    return bMatch;
}

enum class EPage : uint8 { None, Menu, Picker, Saves, Custom, Lobby, Credits, Modal };
struct FHit
{
    UWidget* Widget = nullptr;
    FName Action;
    int32 Step = 0;
    UWidget* Row = nullptr;
};
}

class FTTDMenuInput final : public IInputProcessor
{
    using EPage = TTDMenu::EPage;
    using FHit = TTDMenu::FHit;
    TWeakObjectPtr<UGameInstance> Instance;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UUserWidget> Root;
    TWeakObjectPtr<UUserWidget> Lobby;
    TWeakObjectPtr<UUserWidget> MainMenu;
    TArray<TWeakObjectPtr<UUserWidget>> Modals;
    TWeakObjectPtr<UWidget> Down;
    TWeakObjectPtr<UUserWidget> PressRoot;
    TWeakObjectPtr<UPanelWidget> PressPanel;
    TWeakObjectPtr<USlider> Sliding;
    TWeakObjectPtr<const UInputMappingContext> Map;
    FName Pending;
    EPage Page = EPage::None;
    bool bRestoreCursor = false;
    bool bConsumed = false;

    UWorld* World() const { return Instance.IsValid() ? Instance->GetWorld() : nullptr; }
    void Sound(FName Name) const { UTTDSound::Menu(World(),Name); }

    UEnhancedInputLocalPlayerSubsystem* Input() const
    {
        auto* PC = Controller.Get();
        return PC && PC->GetLocalPlayer() ? PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
    }

    bool Send(FName Action,float Value=1.f) const
    {
        return TTDMenu::Pulse(Input(),Map.Get(),Action,Value);
    }

    void ClearPress()
    {
        Sliding.Reset();
        Down.Reset();
        PressRoot.Reset();
        PressPanel.Reset();
        Pending = NAME_None;
    }

    TWeakObjectPtr<UGameViewportClient> CursorViewport;
    TSharedPtr<SWidget> OldDefault, OldHand, BikeCursor;
    bool bUsedSoftware = false;
    TMap<TWeakObjectPtr<UWidget>,TWeakPtr<SWidget>> Plates;

    void SetMenuCursor(UGameViewportClient* VP)
    {
        if (CursorViewport.Get()==VP && (VP || !BikeCursor)) return;
        if (auto* Old = CursorViewport.Get())
        {
            if (Old->GetSoftwareCursorWidget(EMouseCursor::Default)==BikeCursor)
                Old->SetSoftwareCursorWidget(EMouseCursor::Default,OldDefault);
            if (Old->GetSoftwareCursorWidget(EMouseCursor::Hand)==BikeCursor)
                Old->SetSoftwareCursorWidget(EMouseCursor::Hand,OldHand);
            Old->SetUseSoftwareCursorWidgets(bUsedSoftware);
        }
        OldDefault.Reset();
        OldHand.Reset();
        BikeCursor.Reset();
        CursorViewport = VP;
        if (!VP) return;
        bUsedSoftware = VP->GetIsUsingSoftwareCursorWidgets();
        OldDefault = VP->GetSoftwareCursorWidget(EMouseCursor::Default);
        OldHand = VP->GetSoftwareCursorWidget(EMouseCursor::Hand);
        BikeCursor = SNew(TTDMenu::SBikeCursor);
        VP->SetSoftwareCursorWidget(EMouseCursor::Default,BikeCursor);
        VP->SetSoftwareCursorWidget(EMouseCursor::Hand,BikeCursor);
        VP->SetUseSoftwareCursorWidgets(true);
    }

    void Release()
    {
        SetMenuCursor(nullptr);
        for (auto It=Plates.CreateIterator();It;++It)
            if (!It.Key().IsValid() || !It.Value().IsValid()) It.RemoveCurrent();
        ClearPress();
        if (auto* PC = Controller.Get(); PC && PC->bShowMouseCursor)
        {
            PC->SetShowMouseCursor(bRestoreCursor);
            if (!bRestoreCursor && PC->GetWorld() == World() && !PC->IsActorBeingDestroyed())
                PC->SetInputMode(FInputModeGameOnly());
        }
        Controller.Reset();
        Root.Reset();
        Map.Reset();
        Page = EPage::None;
        bConsumed = false;
    }

    bool Active(FSlateApplication& App) const
    {
        if (!Controller.IsValid() || !Root.IsValid() || !Root->IsInViewport() || !TTDMenu::Visible(Root.Get())) return false;
        UGameViewportClient* VP = World() ? World()->GetGameViewport() : nullptr;
        auto View = VP ? VP->GetGameViewportWidget() : nullptr;
        if (!View) return false;
#if WITH_EDITOR
        static const bool bOffscreenTest = TTDMenu::MouseTestEnabled() && FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"));
        if (bOffscreenTest) return true;
#endif
        auto Window = App.FindWidgetWindow(View.ToSharedRef());
        return Window && Window == App.GetActiveTopLevelWindow() && !App.GetActiveModalWindow();
    }

    UPanelWidget* Current() const
    {
        using namespace TTDMenu;
        if (Page != EPage::Menu || !Root.IsValid() || Field(Root.Get(),TEXT("targetButtons"))) return nullptr;
        if (Visible(Child(Root.Get(),TEXT("canvas_Start")))) return nullptr;
        auto* Main = Child(Root.Get(),TEXT("canvas_Main"));
        if (Main && !Visible(Main)) return nullptr;
        auto* Buttons = Cast<UPanelWidget>(Field(Root.Get(),TEXT("currentButtons")));
        return Visible(Buttons) && Buttons->GetRenderOpacity() >= .99f ? Buttons : nullptr;
    }

    bool SamePage() const
    {
        return PressRoot.IsValid() && PressRoot == Root && !PressPanel.IsStale() && PressPanel.Get() == Current();
    }

    bool Select(UWidget* Slot)
    {
        using namespace TTDMenu;
        UPanelWidget* Panel = Current();
        if (!Slot || !Panel || Slot->GetParent() != Panel || !Visible(Slot)) return false;
        auto* HUD = Controller->GetHUD();
        if (Field(HUD,TEXT("_selectedButton")) == Slot || Field(HUD,TEXT("_selected_button")) == Slot) return true;
        if (!PickerCall(Root.Get(),TEXT("SelectButton"),Slot)) return false;
        auto* Click = Cast<UAudioComponent>(Field(Root.Get(),TEXT("sound_click")));
        if (!Click || !Click->IsPlaying()) Sound(TEXT("Navigate"));
        return true;
    }

    // Only the visible control under the pointer can be pressed. No arithmetic on
    // a filtered menu index, and no second dispatch to the native arrow buttons.
    FHit Setting(UWidget* Row, FVector2D Point) const
    {
        using namespace TTDMenu;
        UWidget* Value = Child(Row,TEXT("uw_settings_float"));
        if (!Value) Value = Child(Row,TEXT("uw_settings_bool"));
        if (!Value) return {};
        for (int32 Delta : {-1,1})
        {
            auto* Arrow = Child(Value,Delta < 0 ? TEXT("btn_left") : TEXT("btn_right"));
            if (Hit(Arrow,Point)) return {Arrow,TEXT("Step"),Delta,Row};
        }
        if (auto* Slider = Cast<USlider>(Child(Value,TEXT("Slider"))); Visible(Slider))
        {
            // DPI rounding can put the extreme right endpoint just beyond the
            // half-open Slate rect. Arrows above still have priority.
            const auto& G = Slider->GetCachedGeometry();
            const FVector2D P = G.AbsoluteToLocal(Point);
            const auto Size = G.GetLocalSize();
            if (Hit(Slider,Point) || (Hit(Value,Point) && Size.X > 1 && P.X >= -1. && P.X <= Size.X + 1.
                && P.Y >= 0. && P.Y <= Size.Y)) return {Slider,TEXT("Slider"),0,Row};
        }
        if (Hit(Value,Point))
        {
            const auto& G = Value->GetCachedGeometry();
            return {Value,TEXT("Step"),G.AbsoluteToLocal(Point).X < .5f*G.GetLocalSize().X ? -1 : 1,Row};
        }
        return {Row,TEXT("Focus"),0,Row};
    }

    FName HintAction(UWidget* W) const
    {
        if (!IsValid(W)) return NAME_None;
        const auto* Action = FindFProperty<FNameProperty>(W->GetClass(),TEXT("action_key"));
        const FName Id = Action ? Action->GetPropertyValue_InContainer(W) : NAME_None;
        auto* Key = TTDMenu::Field(W,TEXT("Keyboard Key"));
        const FString Icon = Key ? Key->GetName() : FString();
        if (Id==TEXT("back") || Icon.Contains(TEXT("_ESC_"))) return TEXT("Back");
        if (Page==EPage::Menu)
        {
            if (Id==TEXT("settings_apply")) return TEXT("Apply");
            if (Id==TEXT("select") || Icon.Contains(TEXT("_E_")) || Icon.Contains(TEXT("_ENTER_")))
                return TEXT("IA_MenuSubmit");
        }
        if (Page==EPage::Lobby)
        {
            if (Id==TEXT("leaveLobby")) return TEXT("Back");
            if (Id==TEXT("toggleReady") || Icon.Contains(TEXT("_Space"))) return TEXT("ia_lobby_ready");
            if (Id==TEXT("settings") || Icon.Contains(TEXT("_TAB_"))) return TEXT("ia_lobby_settings");
            if (Id==TEXT("invite") || Icon.Contains(TEXT("_F1_"))) return TEXT("ia_lobby_invite");
        }
        return NAME_None;
    }

    void Decorate(UWidget* W)
    {
        using namespace TTDMenu;
        auto* Item = Cast<UUserWidget>(W);
        UWidget* RootWidget = Item ? Item->GetRootWidget() : nullptr;
        TSharedPtr<SWidget> Slate = RootWidget ? RootWidget->GetCachedWidget() : nullptr;
        if (!Slate || Slate->GetType()!=TEXT("SOverlay") || Plates.FindRef(W).Pin()==Slate) return;
        auto* Row = Child(Item,TEXT("HorizontalBox_40"));
        auto* Slot = Row ? Cast<UOverlaySlot>(Row->Slot) : nullptr;
        if (!Slot || HintAction(W).IsNone()) return;
        Slot->SetPadding(FMargin(12,5,21,5));
        auto Overlay = StaticCastSharedPtr<SOverlay>(Slate);
        static const FSlateRoundedBoxBrush Shadow(FLinearColor(.1f,.06f,.018f,.35f),9.f);
        Overlay->AddSlot(-3).Padding(3,4,6,0)
        [
            SNew(SBorder).Visibility(EVisibility::HitTestInvisible).Padding(0).BorderImage(&Shadow)
        ];
        Overlay->AddSlot(-2).Padding(0,0,9,4)
        [
            SNew(SBorder).Visibility(EVisibility::HitTestInvisible).Padding(0)
                .BorderImage_Static(&HintBrush,TWeakObjectPtr<UWidget>(W))
        ];
        Plates.Add(W,Slate);
#if WITH_EDITOR
        if (MouseTestEnabled())
            UE_LOG(LogTemp,Display,TEXT("TTDMouse plate=%s action=%s"),*W->GetName(),*HintAction(W).ToString());
#endif
    }

    // Dynamic uw_key children are rebuilt when the page or input device changes.
    // Backplates and pointer routing must follow the same list, including the host's map shortcut.
    FHit Hint(UUserWidget* UI, TOptional<FVector2D> Point)
    {
        using namespace TTDMenu;
        for (FName Name : {FName(TEXT("keyHelper")),FName(TEXT("LobbyDifficultiSettings"))})
        {
            if (Page!=EPage::Lobby && Name!=TEXT("keyHelper")) break;
            auto* Helper = Child(UI,Name);
            if (!Visible(Helper) || (Point && !Hit(Helper,*Point))) continue;
            auto* Keys = Cast<UPanelWidget>(Child(Helper,TEXT("HorizontalBox")));
            if (!Visible(Keys)) continue;
            for (int32 I=0; I<Keys->GetChildrenCount(); ++I)
            {
                auto* W = Keys->GetChildAt(I);
                if (!Point) { Decorate(W); continue; }
                if (!Hit(W,*Point)) continue;
                const auto& G = W->GetCachedGeometry();
                if (G.AbsoluteToLocal(*Point).X>G.GetLocalSize().X-9.) continue;
                const FName Action = HintAction(W);
                if (!Action.IsNone()) return {W,Action};
            }
        }
        return {};
    }

    FHit Find(FVector2D Point, bool bHover)
    {
        using namespace TTDMenu;
        auto* UI = Root.Get();
        if (!UI || !Hit(UI,Point)) return {};
        if (Page == EPage::Menu)
        {
            if (auto* Row = RowAt(Current(),Point))
            {
                if (bHover) Select(Row);
                FHit Control = Setting(Row,Point);
                return Control.Widget ? Control : FHit{Row,TEXT("Press"),0,Row};
            }
            if (Current()) return Hint(UI,Point);
        }
        else if (Page == EPage::Picker)
        {
            const FName Tag = Layer(UI);
            if (Tag == TEXT("UI.MapPicker.Difficulty"))
            {
                UWidget* Difficulty = Child(UI,TEXT("difficulty_picker"));
                for (int32 I : {-1,1})
                {
                    auto* Arrow = Child(Difficulty,I < 0 ? TEXT("Button_Previous") : TEXT("Button_Next"));
                    if (Hit(Arrow,Point)) return {Arrow,TEXT("Difficulty"),I,Difficulty};
                }
                if (Hit(Difficulty,Point)) return {Difficulty,TEXT("ia_mapPicker_submit")};
            }
            if (Tag == TEXT("UI.MapPicker.Difficulty") || Tag == TEXT("UI.MapPicker.PreStart"))
                for (auto Key : {TEXT("keyHelper_confirmDifficulty"),TEXT("keyHelper_confirmDifficulty_1"),TEXT("keyHelper_startMatch")})
                    if (auto* W = Child(UI,Key); Hit(W,Point)) return {W,TEXT("ia_mapPicker_submit")};
        }
        else if (Page == EPage::Saves)
        {
            if (auto* Panel = Cast<UPanelWidget>(Child(UI,TEXT("HeaderHB"))))
                for (int32 I=0; I<Panel->GetChildrenCount(); ++I)
                    if (Hit(Panel->GetChildAt(I),Point)) return {Panel->GetChildAt(I),TEXT("Header"),I};
        }
        else if (Page == EPage::Custom)
        {
            if (Map.IsValid() && Map->GetFName() == TEXT("imc_Cust_Meshes"))
            {
                for (int32 Direction : {-1,1})
                    if (auto* Arrow = Child(UI,Direction < 0 ? TEXT("btn_left") : TEXT("btn_right")); Hit(Arrow,Point))
                        return {Arrow,Direction < 0 ? TEXT("ia_button_select_Down") : TEXT("ia_button_select_Up")};
            }
            auto* P = FindFProperty<FArrayProperty>(UI->GetClass(),TEXT("Buttons"));
            if (!P) P = FindFProperty<FArrayProperty>(UI->GetClass(),TEXT("Array_0"));
            auto* Item = P ? CastField<FObjectPropertyBase>(P->Inner) : nullptr;
            if (!Item) return {};
            FScriptArrayHelper Rows(P,P->ContainerPtrToValuePtr<void>(UI));
            for (int32 I=0; I<Rows.Num(); ++I)
            {
                auto* Row = Cast<UWidget>(Item->GetObjectPropertyValue(Rows.GetRawPtr(I)));
                if (!Hit(Row,Point)) continue;
                if (bHover)
                {
                    const int32 At = Index(UI,TEXT("Selected Button"));
                    if (At < 0 || At >= Rows.Num()) return {};
                    for (int32 N=0; N<FMath::Abs(I-At); ++N)
                        Run(UI,At < I ? TEXT("Select Down") : TEXT("Select Up"));
                }
                FHit Control = Setting(Row,Point);
                return Control.Widget ? Control : FHit{Row,TEXT("Custom"),I};
            }
        }
        else if (Page == EPage::Lobby)
        {
            const FName Tag = Layer(UI,TEXT("ui_layer"));
            const bool bMap = Tag == TEXT("UI.Lobby.Settings.Map");
            if (bMap || Tag == TEXT("UI.Lobby.Settings.Difficulty"))
            {
                for (bool bCard : {true,false})
                {
                    UWidget* W = Child(UI,bCard ? TEXT("MapPicker_MapSlot") : TEXT("MapPicker_Difficulty"));
                    if (!Hit(W,Point)) continue;
                    if (bCard != bMap) return {W,TEXT("ia_lobby_settingsVertical"),bCard ? 1 : -1};
                    const auto& G = W->GetCachedGeometry();
                    return {W,TEXT("ia_lobby_settingsHorizontal"),G.AbsoluteToLocal(Point).X < .5f*G.GetLocalSize().X ? -1 : 1};
                }
            }
            return Hint(UI,Point);
        }
        else if (Page == EPage::Credits) return {UI,TEXT("Back")};
        return {};
    }

    bool Back()
    {
        FName Action;
        switch (Page)
        {
            case EPage::Menu: Action = TEXT("IA_MenuCancel"); break;
            case EPage::Picker: Action = TEXT("ia_mapPicker_back"); break;
            case EPage::Lobby: Action = TEXT("ia_lobby_leave"); break;
            case EPage::Custom: Action = TEXT("ia_Back"); break;
            case EPage::Credits: Action = TEXT("ia_Credits_back"); break;
            case EPage::Saves: Action = TEXT("IA_MenuCancel"); break;
            default: return false;
        }
        if (!Send(Action)) return false;
        Sound(TEXT("Back"));
        return true;
    }

    void Activate(const FHit& H)
    {
        using namespace TTDMenu;
        if (H.Action == TEXT("Back")) { Back(); return; }
        if (H.Action == TEXT("Focus") || H.Action == TEXT("Slider")) return;
        if (Page == EPage::Menu && H.Row && !Select(H.Row)) return;
        if (H.Action == TEXT("Step"))
        {
            if (PickerCall(H.Row,TEXT("ChangeValue"),double(H.Step))) Sound(TEXT("Tick"));
        }
        else if (H.Action == TEXT("Difficulty"))
        {
            if (Run(H.Row,H.Step > 0 ? TEXT("SelectNext") : TEXT("SelectPrev"))) Sound(TEXT("Tick"));
        }
        else if (H.Action == TEXT("Header"))
        {
            const int32 At = Index(Root.Get(),TEXT("Selected Header Index"));
            if (At >= 0 && H.Step != At && PickerCall(Root.Get(),TEXT("Header Select"),H.Step-At)) Sound(TEXT("Navigate"));
        }
        else if (H.Action == TEXT("Apply"))
        {
            if (Send(TEXT("IA_SettingApply"))) Sound(TEXT("Apply"));
        }
        else if (H.Action == TEXT("Press"))
        {
            Sound(TEXT("Confirm"));
            Run(H.Row,TEXT("Press"));
        }
        else if (H.Action == TEXT("Custom"))
        {
            if (H.Step == Index(Root.Get(),TEXT("Selected Button")) && Send(TEXT("ia_button_select_Confirm"))) Sound(TEXT("Confirm"));
        }
        else if (Send(H.Action,H.Step ? float(H.Step) : 1.f)) Sound(H.Step ? TEXT("Tick") : TEXT("Confirm"));
    }

    void Refresh()
    {
        using namespace TTDMenu;
        auto* PC = Instance.IsValid() ? Instance->GetFirstLocalPlayerController() : nullptr;
        if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer()) { Release(); return; }
        if (Controller.IsValid() && Controller.Get() != PC) Release();
        auto* HUD = PC->GetHUD();
        UObject* PauseMenu = Field(PC,TEXT("PauseMenuReference"));
        // Most frames are ordinary riding with no foreground UI.
        if (Page == EPage::None && Modals.IsEmpty() && !Lobby.IsValid() && !MainMenu.IsValid()
            && (!HUD || HUD->GetClass()->GetFName() != TEXT("mm_hud_C"))
            && !PauseMenu) return;
        UUserWidget* UI = nullptr;
        EPage Next = EPage::None;
        const TCHAR* Path = nullptr;
        auto Use = [&](UObject* Candidate, EPage Type, const TCHAR* Context)
        {
            auto* W = Cast<UUserWidget>(Candidate);
            if (!UI && Visible(W) && W->IsInViewport() && W->GetWorld() == World())
            {
                UI = W;
                Next = Type;
                Path = Context;
            }
        };
        Modals.RemoveAll([](const auto& W){ return !W.IsValid() || !W->IsInViewport(); });
        // Field resolves a Blueprint property, so guard the lookup itself.
        for (const auto& W : Modals)
        {
            Use(W.Get(),EPage::Modal,nullptr);
            if (UI) break;
        }
        if (!UI) Use(Field(HUD,TEXT("pickerRef")),EPage::Picker,TEXT("/Game/content0/worlds/main_menu_new/input/mapPicker/imc_mapPicker.imc_mapPicker"));
        if (!UI) Use(Field(HUD,TEXT("saveLoaderRef")),EPage::Saves,TEXT("/Game/content0/worlds/main_menu_new/input/IMC_Menu.IMC_Menu"));
        if (!UI) Use(Field(HUD,TEXT("Credits Ref")),EPage::Credits,TEXT("/Game/content0/worlds/main_menu_new/input/Credits/imc_Credits.imc_Credits"));
        if (!UI) Use(Field(HUD,TEXT("Current Layout")),EPage::Custom,TEXT("/Game/content0/worlds/main_menu_new/input/Customization/imc_Customization.imc_Customization"));
        if (!UI) Use(Lobby.Get(),EPage::Lobby,TEXT("/Game/content0/worlds/lobby_new/scripts/input/imc_lobby.imc_lobby"));
        const TCHAR* MenuPath = TEXT("/Game/content0/worlds/main_menu_new/input/IMC_Menu.IMC_Menu");
        if (!UI) Use(PauseMenu,EPage::Menu,MenuPath);
        if (!UI) Use(Field(HUD,TEXT("menu_ref")),EPage::Menu,MenuPath);
        if (!UI) Use(Field(PC,TEXT("menu")),EPage::Menu,MenuPath);
        if (!UI) Use(MainMenu.Get(),EPage::Menu,MenuPath);
        if (!UI) { if (Page != EPage::None) Release(); return; }
        if (UI != Root.Get() || !Controller.IsValid())
        {
            ClearPress();
            if (!Controller.IsValid())
            {
                bRestoreCursor = PC->bShowMouseCursor && UI != PauseMenu;
                if (auto* SoundBank = UTTDSound::Get(World())) SoundBank->Prepare(true);
            }
            Controller = PC;
            Page = Next;
            Root = UI;
            Map.Reset();
            FInputModeGameAndUI Mode;
            Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock).SetHideCursorDuringCapture(false);
            PC->SetInputMode(Mode);
            PC->SetShowMouseCursor(true);
            if (UI == PauseMenu) Sound(TEXT("Navigate"));
#if WITH_EDITOR
            if (MouseTestEnabled())
                UE_LOG(LogTemp,Display,TEXT("TTDMouse page=%d root=%s"),int32(Page),*UI->GetName());
#endif
        }
        SetMenuCursor(World()->GetGameViewport());
        if (Page==EPage::Lobby || (Page==EPage::Menu && Current()))
        {
            if (Plates.Num()>24)
                for (auto It=Plates.CreateIterator();It;++It)
                    if (!It.Key().IsValid() || !It.Value().IsValid()) It.RemoveCurrent();
            Hint(UI,TOptional<FVector2D>());
        }
        if (Path && !Map.IsValid()) Map = FindObject<UInputMappingContext>(nullptr,Path);
        if (Page == EPage::Custom && Path)
        {
            auto* Sub = Input();
            if (!Sub || (Map.IsValid() && Sub->HasMappingContext(Map.Get()))) return;
            const auto* MeshMap = FindObject<UInputMappingContext>(nullptr,
                TEXT("/Game/content0/worlds/main_menu_new/input/Customization/imc_Cust_Meshes.imc_Cust_Meshes"));
            Map = MeshMap && Sub->HasMappingContext(MeshMap) ? MeshMap : FindObject<UInputMappingContext>(nullptr,Path);
        }
    }

public:
    explicit FTTDMenuInput(UGameInstance* GI) : Instance(GI) {}
    void Shutdown() { Release(); }
    void Added(UWidget* W, ULocalPlayer*)
    {
        auto* UI = Cast<UUserWidget>(W);
        if (!UI || UI->GetWorld() != World()) return;
        const FName Class = UI->GetClass()->GetFName();
        if (Class == TEXT("uw_menu_C")) MainMenu = UI;
        if (Class == TEXT("uw_lobby_new_C")) Lobby = UI;
        if (Class == TEXT("uw_notification_C") || Class == TEXT("uw_wait_C") || Class == TEXT("uw_wait_init_C")
            || Class == TEXT("uw_wait_loadingLobby_C")) Modals.AddUnique(UI);
    }

    virtual void Tick(const float Delta, FSlateApplication& App, TSharedRef<ICursor> Cursor) override
    {
        Refresh();
#if WITH_EDITOR
        if (TTDMenu::MouseTestEnabled()) Test(App,Delta);
#endif
    }

    virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& E) override
    {
        if (!Active(App) || E.GetCursorDelta().IsNearlyZero()) return false;
        if (Sliding.IsValid())
        {
            if (!SamePage() || !E.IsMouseButtonDown(EKeys::LeftMouseButton)) ClearPress();
            else if (TTDMenu::Drag(Sliding.Get(),E.GetScreenSpacePosition())) Sound(TEXT("Tick"));
            return true;
        }
        if (!bConsumed && (Page == EPage::Menu || Page == EPage::Custom))
            Find(E.GetScreenSpacePosition(),true);
        return false;
    }

    virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& E) override
    {
        if (!Active(App)) return false;
        if (E.GetEffectingButton() == EKeys::RightMouseButton) return Back();
        if (E.GetEffectingButton() != EKeys::LeftMouseButton) return false;
        ClearPress();
        bConsumed = false;
        const FHit H = Find(E.GetScreenSpacePosition(),true);
        if (!H.Widget) return false; // Slate cards, notification buttons and initial AnyKey.
        Down = H.Widget;
        PressRoot = Root;
        PressPanel = Current();
        Pending = H.Action;
        bConsumed = true;
        if (H.Action == TEXT("Slider"))
        {
            Sliding = Cast<USlider>(H.Widget);
            if (TTDMenu::Drag(Sliding.Get(),E.GetScreenSpacePosition())) Sound(TEXT("Tick"));
        }
        return true;
    }

    virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& E) override
    {
        return HandleMouseButtonDownEvent(App,E);
    }

    virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& E) override
    {
        if (!bConsumed || E.GetEffectingButton() != EKeys::LeftMouseButton) return false;
        bConsumed = false;
        const FHit H = Active(App) ? Find(E.GetScreenSpacePosition(),false) : FHit{};
        bool bClick = SamePage() && TTDMenu::ReleasedOn(H.Widget,Down) && Pending == H.Action;
        ClearPress();
        if (bClick) Activate(H);
        return true;
    }

    virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& E, const FPointerEvent*) override
    {
        if (!Active(App) || !E.GetWheelDelta()) return false;
        int32 Step = E.GetWheelDelta() > 0 ? 1 : -1;
        if (Page == EPage::Menu)
        {
            auto* Row = TTDMenu::RowAt(Current(),E.GetScreenSpacePosition());
            if (!Row || !Select(Row) || !Setting(Row,E.GetScreenSpacePosition()).Widget) return false;
            Activate({Row,TEXT("Step"),Step,Row});
            return true;
        }
        if (Page == EPage::Picker && TTDMenu::Layer(Root.Get()) == TEXT("UI.MapPicker.Difficulty"))
        {
            auto* W = TTDMenu::Child(Root.Get(),TEXT("difficulty_picker"));
            if (TTDMenu::Hit(W,E.GetScreenSpacePosition())) { Activate({W,TEXT("Difficulty"),Step,W}); return true; }
        }
        return false;
    }

    virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& E) override
    {
        if (!Active(App) || !Map.IsValid() || !Input() || !Input()->HasMappingContext(Map.Get())) return false;
        for (const auto& M : Map->GetMappings())
        {
            if (M.Key != E.GetKey() || !M.Action) continue;
            const FString A = M.Action->GetName();
            if (A.Contains(TEXT("Cancel")) || A.Contains(TEXT("back")) || A.Contains(TEXT("leave"))) Sound(TEXT("Back"));
            else if (A.Contains(TEXT("Apply"))) Sound(TEXT("Apply"));
            else if (A.Contains(TEXT("Submit")) || A.Contains(TEXT("Confirm")) || A.Contains(TEXT("ready"))
                || A.EndsWith(TEXT("_settings")) || A.EndsWith(TEXT("_invite"))) Sound(TEXT("Confirm"));
            else if (A.Contains(TEXT("MenuSelect")))
            {
                auto* Click = Cast<UAudioComponent>(TTDMenu::Field(Root.Get(),TEXT("sound_click")));
                if (!Click || !Click->IsPlaying()) Sound(TEXT("Navigate"));
            }
            else Sound(TEXT("Tick"));
            break;
        }
        return false;
    }
#if WITH_EDITOR
#include "Tests/TTDMenuPointerTest.inl"
#endif
};

void UTTDMenuPointer::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (!FSlateApplication::IsInitialized() || IsRunningDedicatedServer() || IsRunningCommandlet()) return;
    Processor = MakeShared<FTTDMenuInput>(GetGameInstance());
    FSlateApplication::Get().RegisterInputPreProcessor(Processor,0);
    if (auto* VP = UGameViewportSubsystem::Get())
        VP->OnWidgetAdded.AddSP(Processor.ToSharedRef(),&FTTDMenuInput::Added);
}

void UTTDMenuPointer::Deinitialize()
{
    if (Processor)
    {
        if (auto* VP = UGameViewportSubsystem::Get()) VP->OnWidgetAdded.RemoveAll(Processor.Get());
        if (FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().UnregisterInputPreProcessor(Processor);
            Processor->Shutdown();
        }
        Processor.Reset();
    }
    Super::Deinitialize();
}
