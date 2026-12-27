// Editor-only offscreen integration probe. Click real laid-out widgets without moving the OS cursor.
int32 TestStep = 0;
float TestDelay = 0.f;
int32 TestIndex = -1;
float TestVolume = -1.f;
FName TestPanel;
int32 TitleClick = 0;
float TransitionWait = 0.f;
void Test(FSlateApplication& App, float Delta)
{
    using namespace TTDMenu;
    if (TestStep < 0 || !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))
        || !FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) || !World() || !World()->IsGameWorld()) return;
    const bool bPause = FParse::Param(FCommandLine::Get(),TEXT("TTDMousePause"));
    if (bPause && TestStep <= 1)
    {
        auto* PC = World()->GetFirstPlayerController();
        auto* VP = World()->GetGameViewport();
        if (!PC || !VP || !VP->Viewport || World()->GetTimeSeconds() < 23.f) return;
        PC->InputKey(FInputKeyEventArgs(VP->Viewport,FInputDeviceId::CreateFromInternalId(0),
            EKeys::Escape,TestStep == 0 ? IE_Pressed : IE_Released,FPlatformTime::Cycles64()));
        ++TestStep;
        TestDelay = 1.8f;
        return;
    }
    if ((TestDelay -= Delta) > 0) return;
    if (bPause && TestStep == 3)
    {
        auto* PC = World()->GetFirstPlayerController();
        if (PC && !PC->bShowMouseCursor && Page == EPage::None)
        {
            UE_LOG(LogTemp,Display,TEXT("TTDMouse PASS pause, click resume and cursor release"));
        }
        else
        {
            UE_LOG(LogTemp,Error,TEXT("TTDMouse FAIL cursor after pause"));
        }
        TestStep = -1;
        return;
    }
    if (!Active(App)) return;
    auto* UI = Root.Get();
    if (TestStep >= 13 && TestStep <= 17 && Layer(UI) == TEXT("UI.MapPicker.Transition"))
    {
        TransitionWait += Delta;
        if (TransitionWait < 6.f) return;
    }
    else TransitionWait = 0.f;
    if (!bPause && TestStep == 0 && TitleClick < 2 && FParse::Param(FCommandLine::Get(),TEXT("TTDMouseTitle"))
        && World()->GetTimeSeconds() >= 14.f && (TitleClick == 1 || Visible(Child(UI,TEXT("canvas_Start")))))
    {
        Controller->InputKey(FInputKeyEventArgs(World()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),
            EKeys::LeftMouseButton,TitleClick == 0 ? IE_Pressed : IE_Released,FPlatformTime::Cycles64()));
        ++TitleClick;
        UE_LOG(LogTemp,Display,TEXT("TTDMouse title click %d"),TitleClick);
        return;
    }
    auto* Panel = Current();
    if (TestStep == 0 && (!Panel || !Visible(Child(UI,TEXT("canvas_Main"))) || Visible(Child(UI,TEXT("canvas_Start")))
        || World()->GetTimeSeconds() < 16.f)) return;
    auto Fail = [&](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("TTDMouse FAIL step=%d %s panel=%s map=%s"),TestStep,Reason,*GetNameSafe(Panel),*GetNameSafe(Map.Get()));
        TestStep = -1;
    };
    if (Panel && Panel->GetFName() != TestPanel)
    {
        TestPanel = Panel->GetFName();
        UE_LOG(LogTemp,Display,TEXT("TTDMouse panel=%s map=%s bound=%d cursor=%d"),*TestPanel.ToString(),*GetNameSafe(Map.Get()),
            Input() && Map.IsValid() && Input()->HasMappingContext(Map.Get()),Controller->bShowMouseCursor);
        for (int32 I=0; I<Panel->GetChildrenCount(); ++I)
        {
            auto* W = Panel->GetChildAt(I);
            if (Visible(W)) UE_LOG(LogTemp,Display,TEXT("TTDMouse row=%s opacity=%.2f"),*W->GetName(),W->GetRenderOpacity());
        }
    }
    auto Click = [&](UWidget* W, float X=.5f, bool bCancel=false, bool bRight=false, float DragTo=-1.f)
    {
        if (!W) return false;
        const auto& G = W->GetCachedGeometry();
        FVector2D Pos = G.LocalToAbsolute(G.GetLocalSize() * FVector2D(X,.5));
        const FKey Button = bRight ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
        const TSet<FKey> Held{Button}, Empty;
        FPointerEvent Move(0,Pos,Pos-FVector2D(2,0),Empty,EKeys::Invalid,0,FModifierKeysState());
        HandleMouseMoveEvent(App,Move);
        const FHit H = Find(Pos,false);
        UE_LOG(LogTemp,Display,TEXT("TTDMouse step=%d target=%s hit=%s action=%s pos=%s"),TestStep,*W->GetName(),
            *GetNameSafe(H.Widget),*H.Action.ToString(),*Pos.ToString());
        FPointerEvent Press(0,Pos,Pos,Held,Button,0,FModifierKeysState());
        const bool Took = HandleMouseButtonDownEvent(App,Press);
        FVector2D End = bCancel ? FVector2D(-100,-100) : Pos;
        if (DragTo >= 0)
        {
            End = G.LocalToAbsolute(G.GetLocalSize() * FVector2D(DragTo,.5));
            FPointerEvent DragEvent(0,End,Pos,Held,EKeys::Invalid,0,FModifierKeysState());
            HandleMouseMoveEvent(App,DragEvent);
        }
        FPointerEvent ReleaseEvent(0,End,Pos,Empty,Button,0,FModifierKeysState());
        HandleMouseButtonUpEvent(App,ReleaseEvent);
        return Took;
    };
    auto* Volume = Cast<USlider>(Child(Child(Child(UI,TEXT("settings_audio_sounds")),TEXT("uw_settings_float")),TEXT("Slider")));
    if (bPause)
    {
        if (!Panel || !Controller->bShowMouseCursor || !Click(Child(UI,TEXT("btn_continue_pause"))))
        { Fail(TEXT("pause")); return; }
        ++TestStep;
        TestDelay=1.5f;
        return;
    }
    auto* Toggle = Child(UI,TEXT("settings_control_invert_mouse"));
    auto* Value = Child(Toggle,TEXT("uw_settings_bool"));
    const int32 At = Index(Toggle,TEXT("Selected Enum Index"));
    auto* Difficulty = Child(UI,TEXT("difficulty_picker"));
    bool Pass = true;
    switch (TestStep)
    {
        case 0: Pass = Controller->bShowMouseCursor && Click(Child(UI,TEXT("btn_settings")),.5f,true); break;
        case 1: Pass = Panel && Panel->GetFName() == TEXT("layout_main") && Click(Child(UI,TEXT("btn_settings"))); break;
        case 2: Pass = Click(Child(UI,TEXT("btn_settings_audio"))); break;
        case 3:
            if (!Volume) { Fail(TEXT("missing slider")); return; }
            TestVolume = Volume->GetValue();
            Pass = Click(Volume,.62f,false,false,.37f) && FMath::IsNearlyEqual(Volume->GetValue(),FMath::Lerp(Volume->GetMinValue(),Volume->GetMaxValue(),.37f),.001f);
            break;
        case 4:
            Pass = Volume && Click(Volume,(TestVolume-Volume->GetMinValue())/(Volume->GetMaxValue()-Volume->GetMinValue()))
                && FMath::IsNearlyEqual(Volume->GetValue(),TestVolume,.001f);
            if (Volume) Volume->SetValue(TestVolume);
            break;
        case 5: case 9: case 10: Pass = Click(UI,.5f,false,true); break;
        case 6: Pass = Click(Child(UI,TEXT("btn_settings_control"))); break;
        case 7:
            TestIndex = At;
            Pass = At >= 0 && Click(Child(Value,At ? TEXT("btn_left") : TEXT("btn_right")))
                && Index(Toggle,TEXT("Selected Enum Index")) == 1-At;
            break;
        case 8:
            Pass = At == 1-TestIndex && Click(Child(Value,At ? TEXT("btn_left") : TEXT("btn_right")))
                && Index(Toggle,TEXT("Selected Enum Index")) == TestIndex;
            break;
        case 11: Pass = Click(Child(UI,TEXT("btn_newGame"))); break;
        case 12: Pass = Click(Child(UI,TEXT("btn_single"))); break;
        case 13:
        {
            if (Page != EPage::Picker || Layer(UI) != TEXT("UI.MapPicker.Map")) { Fail(TEXT("solo picker")); return; }
            UE_LOG(LogTemp,Display,TEXT("TTDMouse PASS click/cancel, volume, enum both directions, back, solo picker"));
            const auto& G = UI->GetCachedGeometry();
            const FVector2D Pos = G.LocalToAbsolute(G.GetLocalSize() * FVector2D(.90f,.34f));
            const auto Path = App.LocateWindowUnderMouse(Pos,App.GetInteractiveTopLevelWindows());
            const TSet<FKey> Held{EKeys::LeftMouseButton}, Empty;
            FPointerEvent Move(0,Pos,Pos-FVector2D(3,0),Empty,EKeys::Invalid,0,FModifierKeysState());
            FPointerEvent DownEvent(0,Pos,Pos,Held,EKeys::LeftMouseButton,0,FModifierKeysState());
            FPointerEvent UpEvent(0,Pos,Pos,Empty,EKeys::LeftMouseButton,0,FModifierKeysState());
            if (!Path.IsValid()) { Fail(TEXT("missing slate path")); return; }
            App.RoutePointerMoveEvent(Path,Move,false);
            Pass = !HandleMouseButtonDownEvent(App,DownEvent) && App.RoutePointerDownEvent(Path,DownEvent).IsEventHandled();
            App.RoutePointerUpEvent(Path,UpEvent);
            break;
        }
        case 14:
            UE_LOG(LogTemp,Display,TEXT("TTDMouse difficulty layer=%s data=%s widget=%s"),*Layer(UI).ToString(),
                *GetNameSafe(Field(Child(UI,TEXT("pickerSlot_0")),TEXT("Map Data"))),*GetNameSafe(Difficulty));
            Pass = Layer(UI) == TEXT("UI.MapPicker.Difficulty") && Difficulty &&
                GetNameSafe(Field(Child(UI,TEXT("pickerSlot_0")),TEXT("Map Data"))) == TEXT("data_overworld_chaos");
            if (Pass)
            {
                TestIndex = Index(Difficulty,TEXT("SelectedIndex"));
                auto* Arrow = Child(Difficulty,TEXT("Button_Next"));
                if (Visible(Arrow) && Visible(Child(Difficulty,TEXT("arrow_right"))))
                    Pass = Click(Arrow) && Index(Difficulty,TEXT("SelectedIndex")) > TestIndex;
            }
            break;
        case 15: Pass = Click(Difficulty); break;
        case 16: Pass = Layer(UI) == TEXT("UI.MapPicker.PreStart") && Click(UI,.5f,false,true); break;
        case 17:
            Pass = Layer(UI) == TEXT("UI.MapPicker.Difficulty");
            if (Pass) UE_LOG(LogTemp,Display,TEXT("TTDMouse PASS sixth card, difficulty, confirmation and return"));
            break;
        default: return;
    }
    if (!Pass) { Fail(TEXT("unexpected result")); return; }
    ++TestStep;
    TestDelay = TestStep == 13 ? 3.f : 1.65f;
}
