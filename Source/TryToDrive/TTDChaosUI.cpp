#include "TTDChaosMode.h"
#include "TTDRideFX.h"
#include "TTDSound.h"
#include "TTDMenuCall.h"
#include "TTDChaosEvents.h"
#include "Widgets/Notifications/SProgressBar.h"
#if TT_ENABLE_PRACTICE
#include "TTDTeleportDebug.h"
#endif
#include "Blueprint/UserWidget.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/PanelWidget.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "Internationalization/Culture.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/StructOnScope.h"
#endif
#if WITH_EDITOR && TT_ENABLE_PRACTICE
#include "Misc/Paths.h"
#include "UnrealClient.h"
#endif
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
bool IsRussian()
{
    return FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("ru");
}

FText Local(const TCHAR* Ru, const TCHAR* En)
{
    return FText::FromString(IsRussian() ? Ru : En);
}

using TTDMenu::Field;
using TTDMenu::Layer;
using TTDMenu::PickerCall;

bool SetSlot(UObject* Slot, UObject* Data)
{
    return PickerCall(Slot, TEXT("Set Map Data"), Data) && Field(Slot, TEXT("Map Data")) == Data
        && PickerCall(Slot, TEXT("Check Saves"), Data);
}

bool FirstCard(UObject* Picker)
{
    const auto* Index = Picker ? FindFProperty<FIntProperty>(Picker->GetClass(), TEXT("SelectedMapIndex")) : nullptr;
    return Index && Index->GetPropertyValue_InContainer(Picker) == 0;
}

#if TT_ENABLE_PRACTICE
bool ActivateMenuSlot(UWorld* World, FName Name)
{
    for (TObjectIterator<UUserWidget> It; It; ++It)
    {
        if (It->GetClass()->GetFName() != TEXT("uw_menu_C") || It->GetWorld() != World || !It->IsInViewport()) continue;
        auto* Slot = It->GetWidgetFromName(Name);
        auto* Action = Slot ? FindFProperty<FMulticastDelegateProperty>(Slot->GetClass(), TEXT("CustomAction")) : nullptr;
        if (!Action || !Action->SignatureFunction || Action->SignatureFunction->NumParms != 0) return false;
        const auto* Event = Action->GetMulticastDelegate(Action->ContainerPtrToValuePtr<void>(Slot));
        if (!Event || !Event->IsBound()) return false;
        Event->ProcessDelegate<UObject>(nullptr);
        UE_LOG(LogTemp, Display, TEXT("TTDChaos activated %s"), *Name.ToString());
        return true;
    }
    return false;
}
#endif

struct FHint
{
    FName Key;
    const TCHAR* TitleRu;
    const TCHAR* TitleEn;
    const TCHAR* HelpRu;
    const TCHAR* HelpEn;
};
const FHint* Hint(FName Key, bool bSolo = false)
{
    static const FHint SoloSwap = {TEXT("T01"), TEXT("Руль и педали"), TEXT("Swap controls"),
        TEXT("Руль вправо — едем вперёд, влево — назад. Вперёд поворачивает вправо, назад — влево."),
        TEXT("Steer right to go forward, left to reverse. Forward turns right, reverse turns left.")};
    if (bSolo && Key == SoloSwap.Key) return &SoloSwap;
    static const FHint Hints[] = {
        {TEXT("T01"), TEXT("Смена ролей"), TEXT("Switch roles"), TEXT("Поменяйтесь задачами. Один рулит, второй управляет педалями."), TEXT("Swap jobs. One steers, the other controls the pedals.")},
        {TEXT("T02"), TEXT("Резкий отклик"), TEXT("Quick response"), TEXT("Предел скорости удвоен. Руль и педали реагируют резче."), TEXT("Twice the top speed. Use a light touch.")},
        {TEXT("T04"), TEXT("Всё наоборот"), TEXT("Reversed controls"), TEXT("Лево и право поменялись местами. Вперёд и назад тоже."), TEXT("Left and right are swapped. So are forward and reverse.")},
        {TEXT("T05"), TEXT("Круиз-контроль"), TEXT("Cruise control"), TEXT("После загрузки нажмите «Вперёд». Удерживайте «Назад» для заднего хода."), TEXT("After loading, press forward to start. Hold reverse to back up.")},
        {TEXT("T06"), TEXT("От первого лица"), TEXT("First person"), TEXT("Осматривайтесь мышью или правым стиком."), TEXT("Look around with the mouse or right stick.")},
        {TEXT("T07"), TEXT("Вид сверху"), TEXT("Bird’s-eye view"), TEXT("Камера над байком. Следите за краями платформ."), TEXT("The camera looks down. Watch the platform edges.")},
        {TEXT("T08"), TEXT("Рыбий глаз"), TEXT("Fisheye"), TEXT("По краям кадра дорога изгибается. Держите цель по центру."), TEXT("Obstacles may look further away than they are.")},
        {TEXT("T09"), TEXT("Селфи"), TEXT("Selfie"), TEXT("Поворачивайте камеру мышью или правым стиком на 75° в каждую сторону."), TEXT("Pan 75° either way with the mouse or right stick.")},
        {TEXT("T10"), TEXT("Туман"), TEXT("Fog"), TEXT("Смотрите под колёса и сбавляйте скорость перед прыжками."), TEXT("Watch the road and slow down before jumps.")},
        {TEXT("T11"), TEXT("Ночной заезд"), TEXT("Night ride"), TEXT("Луна освещает трассу. Рулём направляйте свет фары."), TEXT("Follow the moonlit road and steer the headlight.")},
        {TEXT("T12"), TEXT("Тыква на голове"), TEXT("Pumpkin mask"), TEXT("Смотрите через прорези в тыкве. Осторожно на поворотах."), TEXT("Look through the two cutouts. Take care on turns.")},
        {TEXT("Z01"), TEXT("Большое переднее колесо"), TEXT("Big front wheel"), TEXT("Переднее колесо выше. Оставляйте место над рулём."), TEXT("Allow extra clearance above the handlebars.")},
        {TEXT("Z02"), TEXT("Большое заднее колесо"), TEXT("Big rear wheel"), TEXT("Заднее колесо выше. Осторожнее на перегибах."), TEXT("Leave room for the rear wheel at crests.")},
        {TEXT("Z03"), TEXT("Длинный велосипед"), TEXT("Long bike"), TEXT("Колёса дальше друг от друга. Начинайте поворот заранее."), TEXT("The wheelbase is longer. Turn earlier.")},
        {TEXT("Z04"), TEXT("Короткий велосипед"), TEXT("Short bike"), TEXT("На короткой базе повороты резче. Рулите плавно."), TEXT("The wheelbase is shorter. Steer gently.")},
        {TEXT("Z06"), TEXT("Овальные колёса"), TEXT("Oval wheels"), TEXT("Байк раскачивается в такт вращению колёс. Подберите скорость."), TEXT("The bike rocks as the wheels rotate. Find your rhythm.")},
        {TEXT("Z07"), TEXT("Шары вместо колёс"), TEXT("Ball wheels"), TEXT("Байк скользит вбок. Снижайте скорость до поворота."), TEXT("The bike slides sideways. Slow down before turns.")},
        {TEXT("Z08"), TEXT("Зонт"), TEXT("Umbrella"), TEXT("Прыжки выше и длиннее. Начинайте прыжок раньше."), TEXT("Jumps are higher and longer. Take off earlier.")},
        {TEXT("Z09"), TEXT("Метеоритный дождь"), TEXT("Meteor shower"), TEXT("Раскалённые метки на дороге показывают, куда упадут метеориты."), TEXT("Avoid the glowing marks where meteors will land.")},
        {TEXT("E01"), TEXT("НЛО"), TEXT("UFO"), TEXT("Лучи подхватят байк внутри кольца. Ускорьтесь, чтобы уйти, или используйте луч для прыжка."), TEXT("Leave the ring to escape or ride the beam for extra height.")},
        {TEXT("E02"), TEXT("Кувшины"), TEXT("Water pitchers"), TEXT("Берегите воду на поворотах и при посадке. Плавная езда восполняет запас."), TEXT("Turn and land gently. A smooth ride refills the pitchers.")},
        {TEXT("E03"), TEXT("Надувной шар"), TEXT("Zorb"), TEXT("Нажмите «Назад» при посадке, чтобы смягчить отскок. Сильный удар лопнет пузырь."), TEXT("Press reverse on landing to soften the bounce. A hard hit bursts the bubble.")},
        {TEXT("E04"), TEXT("Пол — лава"), TEXT("Rising lava"), TEXT("Лава поднимается. Набирайте высоту до следующей контрольной точки."), TEXT("Lava is rising. Climb to the next checkpoint before it catches you.")}
    };
    for (const auto& H : Hints) if (H.Key == Key) return &H;
    return nullptr;
}

const FSlateBrush* White() { return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")); }
const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(238,226,191));
const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(52,49,45));

}

class FTTDMapKeys final : public IInputProcessor
{
    TWeakObjectPtr<UTTDChaosWorld> Owner;
    bool bAnalogHeld = false;
    bool Navigate(int32 Step)
    {
        auto* Menu = Owner.Get();
        if (!Menu || !Menu->Banner || Layer(Menu->Picker.Get()) != TEXT("UI.MapPicker.Map")) return false;
        const int32 Count = Menu->Cards.Num();
        return Count && Menu->SelectCard((Menu->CardIndex + Step + Count) % Count).IsEventHandled();
    }
public:
    explicit FTTDMapKeys(UTTDChaosWorld* InOwner) : Owner(InOwner) {}
    virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
    virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
    {
        const FKey Key = Event.GetKey();
        if (Key == EKeys::A || Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) return Navigate(-1);
        if (Key == EKeys::D || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) return Navigate(1);
        if (!Owner.IsValid() || !Owner->Banner || Layer(Owner->Picker.Get()) != TEXT("UI.MapPicker.Map")) return false;
        if (Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
            return Event.IsRepeat() || Owner->ConfirmCard().IsEventHandled();
        if (Key == EKeys::C || Key == EKeys::Gamepad_FaceButton_Top)
            return Event.IsRepeat() || Owner->SelectCard(Owner->CardIndex == 5 ? 0 : 5).IsEventHandled();
        return false;
    }
    virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& Event) override
    {
        if (Event.GetKey() != EKeys::Gamepad_LeftX) return false;
        const float X = Event.GetAnalogValue();
        if (FMath::Abs(X) < 0.35f) bAnalogHeld = false;
        if (!bAnalogHeld && FMath::Abs(X) > 0.65f)
        {
            bAnalogHeld = true;
            return Navigate(X > 0.f ? 1 : -1);
        }
        return true;
    }
};


namespace
{
bool IsChaosSave(FName Map)
{
    if (Map.IsNone()) return false;
    return FName(*FPackageName::GetShortName(Map.ToString())) == FName(TEXT("overworld_chaos"));
}

// SavDataLib selects the first Singleplayer entry, irrespective of later saves.
struct FChaosContinueData
{
    FArrayProperty* Array = nullptr;
    FArrayProperty* Modifiers = nullptr;
    FNameProperty* Map = nullptr;

    explicit FChaosContinueData(UStruct* Cache)
    {
        auto Find = [](UStruct* Owner, const TCHAR* Prefix) -> FProperty*
        {
            for (TFieldIterator<FProperty> It(Owner); It; ++It)
                if (It->GetName().StartsWith(Prefix)) return *It;
            return nullptr;
        };
        Array = CastField<FArrayProperty>(Find(Cache, TEXT("PlaySavs_")));
        auto* Item = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Item) return;
        Modifiers = CastField<FArrayProperty>(Find(Item->Struct, TEXT("Modifiers_")));
        auto* Tag = Modifiers ? CastField<FStructProperty>(Modifiers->Inner) : nullptr;
        if (Tag && Tag->Struct == FGameplayTag::StaticStruct())
            Map = CastField<FNameProperty>(Find(Item->Struct, TEXT("Map_")));
    }

    bool FirstSoloIsChaos(FScriptArrayHelper& Saves) const
    {
        for (int32 I=0; I<Saves.Num(); ++I)
        {
            const uint8* Entry = Saves.GetRawPtr(I);
            FScriptArrayHelper Tags(Modifiers, Modifiers->ContainerPtrToValuePtr<void>(Entry));
            for (int32 J=0; J<Tags.Num(); ++J)
            {
                if (reinterpret_cast<const FGameplayTag*>(Tags.GetRawPtr(J))->GetTagName() == TEXT("Game.Modifier.Singleplayer"))
                    return IsChaosSave(Map->GetPropertyValue_InContainer(Entry));
            }
        }
        return false;
    }
};
}

void UTTDChaosWorld::FilterLocalContinue(UObject* Menu)
{
    auto* Widget = Cast<UUserWidget>(Menu);
    auto* GI = GetWorld()->GetGameInstance();
    if (!Widget || !GI || FilteredMenu.Get() == Widget || !Widget->IsInViewport()) return;
    auto* Local = Widget->GetWidgetFromName(TEXT("btn_local_cont"));
    auto* Cache = FindFProperty<FStructProperty>(GI->GetClass(), TEXT("cachedData"));
    if (!Local || !Cache) return;
    const FChaosContinueData Data(Cache->Struct);
    if (!Data.Map) return;
    FScriptArrayHelper Saves(Data.Array, Data.Array->ContainerPtrToValuePtr<void>(Cache->ContainerPtrToValuePtr<void>(GI)));
    if (!Saves.Num()) return;
    if (Data.FirstSoloIsChaos(Saves))
    {
        Local->RemoveFromParent();
        UE_LOG(LogTemp, Display, TEXT("TTDChaos local Continue unavailable for Chaos save"));
    }
    FilteredMenu = Widget;
}

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDChaosContinueTest, "TTD.Chaos.LocalContinue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTTDChaosContinueTest::RunTest(const FString& Parameters)
{
    auto* Type = LoadObject<UScriptStruct>(nullptr, TEXT("/Game/content0/scripts/base/SavData/SavData_struct.SavData_struct"));
    if (!TestNotNull(TEXT("Save schema"), Type)) return false;
    const FChaosContinueData Data(Type);
    if (!TestNotNull(TEXT("Map and modifiers"), Data.Map)) return false;
    FStructOnScope Temp(Type);
    FScriptArrayHelper Saves(Data.Array, Data.Array->ContainerPtrToValuePtr<void>(Temp.GetStructMemory()));
    Saves.EmptyValues();
    const auto Single = FGameplayTag::RequestGameplayTag(TEXT("Game.Modifier.Singleplayer"));
    auto Add = [&](FName Name, bool bSolo)
    {
        uint8* Entry = Saves.GetRawPtr(Saves.AddValue());
        Data.Map->SetPropertyValue_InContainer(Entry, Name);
        if (bSolo)
        {
            FScriptArrayHelper Tags(Data.Modifiers, Data.Modifiers->ContainerPtrToValuePtr<void>(Entry));
            *reinterpret_cast<FGameplayTag*>(Tags.GetRawPtr(Tags.AddValue())) = Single;
        }
    };
    TestFalse(TEXT("No save"), Data.FirstSoloIsChaos(Saves));
    Add(TEXT("overworld_chaos"), false);
    TestFalse(TEXT("Network only"), Data.FirstSoloIsChaos(Saves));
    Add(TEXT("overworld"), true);
    Add(TEXT("overworld_chaos"), true);
    TestFalse(TEXT("Classic before Chaos"), Data.FirstSoloIsChaos(Saves));
    Saves.SwapValues(1,2);
    TestTrue(TEXT("Chaos before classic"), Data.FirstSoloIsChaos(Saves));
    TestEqual(TEXT("All saves preserved"), Saves.Num(), 3);
    TestEqual(TEXT("Network save still first"), Data.Map->GetPropertyValue_InContainer(Saves.GetRawPtr(0)), FName(TEXT("overworld_chaos")));
    TestTrue(TEXT("Full package name"), IsChaosSave(TEXT("/Game/content0/worlds/overworld_chaos/Overworld_Chaos")));
    TestFalse(TEXT("Similar name"), IsChaosSave(TEXT("overworld_chaos_demo")));
    TestFalse(TEXT("No map"), IsChaosSave(NAME_None));
    return true;
}
#endif

TStatId UTTDChaosWorld::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTTDChaosWorld, STATGROUP_Tickables);
}

void UTTDChaosWorld::HideBanner()
{
    if (MapKeys && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(MapKeys);
    MapKeys.Reset();
    if (OriginalRow.IsValid()) OriginalRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    OriginalRow.Reset();
    Cards.Reset();
    if (Banner && GetWorld()->GetGameViewport())
        GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Banner.ToSharedRef());
    Banner.Reset();
}

void UTTDChaosWorld::Deinitialize()
{
    HideBanner();
    NormalData = nullptr;
    Picker.Reset();
    Super::Deinitialize();
}

void UTTDChaosWorld::RestoreSlot(bool bRefreshSave)
{
    if (NormalData && Picker.IsValid())
    {
        auto* Slot = Field(Picker.Get(), TEXT("pickerSlot_0"));
        // Check Saves also replaces the current map save in the game instance.
        // Never load Overworld on top of a different card's selection.
        if (bRefreshSave) SetSlot(Slot, NormalData);
        else PickerCall(Slot, TEXT("Set Map Data"), NormalData.Get());
    }
    bPicked = false;
    NormalData = nullptr;
}

bool UTTDChaosWorld::ShowCards(UUserWidget* Current)
{
    auto* Native = Current->GetWidgetFromName(TEXT("MapScroll"));
    auto* Slot0 = Cast<UUserWidget>(Field(Current,TEXT("pickerSlot_0")));
    auto* Chaos = LoadObject<UObject>(nullptr,TEXT("/Game/content0/data/data_map/data_overworld_chaos.data_overworld_chaos"));
    if (!Native || !Slot0 || !Chaos || !FSlateApplication::IsInitialized()) return false;
    auto Row = SNew(SHorizontalBox);
    const TWeakObjectPtr<UTTDChaosWorld> Weak(this);
    Cards.Reset();
    // Six separate instances of the game's own animated card. The hidden native
    // selector still owns the difficulty flow, map save and travel.
    for (int32 I = 0; I < 6; ++I)
    {
        auto* Data = I == 5 ? Chaos :
            Field(Field(Current, FName(*FString::Printf(TEXT("pickerSlot_%d"),I))), TEXT("Map Data"));
        auto* Card = CreateWidget<UUserWidget>(GetWorld(), Slot0->GetClass());
        if (!Card || !Data) { Cards.Reset(); return false; }
        // Construct reads Map Data immediately when Slate takes the widget.
        auto* Property = FindFProperty<FObjectPropertyBase>(Card->GetClass(),TEXT("Map Data"));
        if (!Property || !Data->IsA(Property->PropertyClass)) { Cards.Reset(); return false; }
        Property->SetObjectPropertyValue_InContainer(Card,Data);
        Cards.Add(Card);
        auto Widget = Card->TakeWidget();
        if (!SetSlot(Card, Data)) { Cards.Reset(); return false; }
        Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)
        [
            SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").IsFocusable(false).ContentPadding(0)
                .OnHovered_Lambda([Weak,I]{ if (Weak.IsValid()) Weak->SelectCard(I); })
                .OnClicked_Lambda([Weak,I]{
                    if (!Weak.IsValid() || !Weak->SelectCard(I).IsEventHandled()) return FReply::Unhandled();
                    return Weak->ConfirmCard();
                })
            [
                SNew(SBox).WidthOverride(326).HeightOverride(506)
                .Visibility(EVisibility::HitTestInvisible)[Widget]
            ]
        ];
    }
    OriginalRow = Native;
    Native->SetVisibility(ESlateVisibility::Hidden);
    Banner = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
        + SVerticalBox::Slot().FillHeight(0.12f)[SNew(SSpacer).Visibility(EVisibility::HitTestInvisible)]
        + SVerticalBox::Slot().FillHeight(0.48f).Padding(22,0)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)[Row]
        ]
        + SVerticalBox::Slot().FillHeight(0.40f)[SNew(SSpacer).Visibility(EVisibility::HitTestInvisible)];
    GetWorld()->GetGameViewport()->AddViewportWidgetContent(Banner.ToSharedRef(),11);
    MapKeys = MakeShared<FTTDMapKeys>(this);
    FSlateApplication::Get().RegisterInputPreProcessor(MapKeys, 0);
    CardIndex = INDEX_NONE;
    SelectCard(0);
    return true;
}

FReply UTTDChaosWorld::SelectCard(int32 Index)
{
    if (!Cards.IsValidIndex(Index) || !Picker.IsValid() || Layer(Picker.Get()) != TEXT("UI.MapPicker.Map"))
        return FReply::Unhandled();
    if (Index == CardIndex) return FReply::Handled();
    if (bPicked && Index != 5) RestoreSlot(false);
    if (Index != 5 && !PickerCall(Picker.Get(), TEXT("Select Map"), Index)) return FReply::Unhandled();
    if (CardIndex != INDEX_NONE) UTTDSound::Menu(GetWorld(),TEXT("Navigate"));
    CardIndex = Index;
    for (int32 I = 0; I < Cards.Num(); ++I)
    {
        Cards[I]->SetRenderOpacity(I == Index ? 1.f : 0.79f);
        Cards[I]->SetRenderScale(I == Index ? FVector2D(1.05,1.05) : FVector2D(0.96,0.96));
        Cards[I]->SetRenderTransformPivot(FVector2D(0.5,0.5));
    }
    if (Index == 5) return SelectOverworld(true);
    UObject* Backing = Field(Picker.Get(), FName(*FString::Printf(TEXT("pickerSlot_%d"),Index)));
    // A card preview queried every map save. Rebind the actual selected save last.
    PickerCall(Backing, TEXT("Check Saves"), Field(Backing,TEXT("Map Data")));
    return FReply::Handled();
}

FReply UTTDChaosWorld::ConfirmCard()
{
    if (!Picker.IsValid() || !Cards.IsValidIndex(CardIndex) || Layer(Picker.Get()) != TEXT("UI.MapPicker.Map"))
        return FReply::Unhandled();
    if ((CardIndex == 5) != bPicked || IsLocalCoop()) return FReply::Unhandled();
    UTTDSound::Menu(GetWorld(),TEXT("Confirm"));
    if (CardIndex == 5) return ConfirmOverworld();
    return PickerCall(Picker.Get(), TEXT("Confirm Map"), CardIndex) ? FReply::Handled() : FReply::Unhandled();
}


FReply UTTDChaosWorld::SelectOverworld(bool bChaos)
{
    if (!Picker.IsValid() || Layer(Picker.Get()) != TEXT("UI.MapPicker.Map")) return FReply::Unhandled();
    if (!PickerCall(Picker.Get(), TEXT("Select Map"), 0)) return FReply::Unhandled();
    if (!bChaos)
    {
        RestoreSlot();
        return FReply::Handled();
    }
    if (bPicked) return FReply::Handled();
    UObject* Slot = Field(Picker.Get(), TEXT("pickerSlot_0"));
    UObject* Data = LoadObject<UObject>(nullptr, TEXT("/Game/content0/data/data_map/data_overworld_chaos.data_overworld_chaos"));
    NormalData = Field(Slot, TEXT("Map Data"));
    if (!NormalData || !Data || !SetSlot(Slot, Data))
    {
        RestoreSlot();
        UE_LOG(LogTemp, Error, TEXT("TTDChaos picker integration failed"));
        return FReply::Unhandled();
    }
    bPicked = true;
    UE_LOG(LogTemp, Display, TEXT("TTDChaos picker selected %s"), *Data->GetName());
    return FReply::Handled();
}

FReply UTTDChaosWorld::ConfirmOverworld()
{
    if (!FirstCard(Picker.Get()) || Layer(Picker.Get()) != TEXT("UI.MapPicker.Map"))
        return FReply::Unhandled();
    return PickerCall(Picker.Get(), TEXT("Confirm Map"), 0) ? FReply::Handled() : FReply::Unhandled();
}

void UTTDChaosWorld::Tick(float DeltaTime)
{
    UGameViewportClient* VP = GetWorld()->GetGameViewport();
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !VP || !PC->GetHUD()) return;
    auto* Current = Cast<UUserWidget>(Field(PC->GetHUD(), TEXT("pickerRef")));
    if ((!Current || !Current->IsInViewport()) && GetWorld()->GetTimeSeconds() >= NextContinueCheck)
    {
        NextContinueCheck = GetWorld()->GetTimeSeconds() + 0.25f;
        auto* Existing = Cast<UUserWidget>(FilteredMenu.Get());
        if (!Existing || !Existing->IsInViewport())
        {
            // The first menu is added to the viewport without storing menu_ref.
            for (TObjectIterator<UUserWidget> It; It; ++It)
            {
                if (It->GetClass()->GetFName() == TEXT("uw_menu_C") && It->GetWorld() == GetWorld() && It->IsInViewport())
                {
                    FilterLocalContinue(*It);
                    break;
                }
            }
        }
    }
#if TT_ENABLE_PRACTICE
    static const bool bMenuTest = FParse::Param(FCommandLine::Get(), TEXT("TTDChaosMenuTest"));
    if (bMenuTest && GetWorld()->GetTimeSeconds() > 5)
    {
        int32& Stage = MenuTestStage;
        auto Event = [](UObject* Target, FName Name)
        {
            UFunction* Fn = Target ? Target->FindFunction(Name) : nullptr;
            if (Fn && Fn->NumParms == 0) Target->ProcessEvent(Fn, nullptr);
            UE_LOG(LogTemp, Display, TEXT("TTDChaos menu test event=%s valid=%d"), *Name.ToString(), Fn != nullptr);
        };
        const FName CurrentLayer = Layer(Current);
        if (FParse::Param(FCommandLine::Get(), TEXT("TTDChaosSoloPath")) && Stage <= 0)
        {
            const float Seconds = GetWorld()->GetTimeSeconds();
            if (Stage == 0 && Seconds > 17.f && ActivateMenuSlot(GetWorld(), TEXT("btn_newGame"))) Stage = -1;
            if (Stage == -1 && Seconds > 19.f && ActivateMenuSlot(GetWorld(), FParse::Param(FCommandLine::Get(), TEXT("TTDLocalPicker")) ? TEXT("btn_local") : TEXT("btn_single"))) Stage = 1;
            return;
        }
        if (Stage == 0)
        {
            ++Stage;
            if (FParse::Param(FCommandLine::Get(), TEXT("TTDChaosLoadTest")))
                Event(GetWorld()->GetGameInstance(), TEXT("Set Is Load? True"));
            Event(PC->GetHUD(), TEXT("Open Map Picker"));
            return;
        }
#if WITH_EDITOR
        // The interactive preview leaves control with the player on the map picker.
        if (Stage == 1 && Current && CurrentLayer == TEXT("UI.MapPicker.Map") &&
            FParse::Param(FCommandLine::Get(), TEXT("TTDLocalPicker")))
        {
            UE_LOG(LogTemp, Display, TEXT("Local picker pending=%d extra=%d"), IsLocalCoop(), Cards.Num());
            PickerShotAt = GetWorld()->GetTimeSeconds() + 2.5f;
            Stage = 6;
        }
        if (Stage == 1 && Banner && GetWorld()->GetTimeSeconds() > 7.f
            && FParse::Param(FCommandLine::Get(), TEXT("TTDChaosPickerPreview")))
        {
            if (SelectCard(5).IsEventHandled())
            {
                Stage = 6;
                PickerShotAt = GetWorld()->GetTimeSeconds() + 2.f;
            }
            else
            {
                Stage = 7; // A failed preview must never fall through to automatic confirmation.
                UE_LOG(LogTemp, Error, TEXT("TTDChaos preview selection failed"));
            }
        }
        if (Stage == 6 && GetWorld()->GetTimeSeconds() >= PickerShotAt && !FScreenshotRequest::IsScreenshotRequested())
        {
            Stage = 7;
            if (Current && (Banner || IsLocalCoop()) && CurrentLayer == TEXT("UI.MapPicker.Map"))
            {
                const FString Filename = FPaths::Combine(FPaths::ProjectSavedDir(),
                    FString::Printf(TEXT("TTDPicker-%u.png"), FPlatformProcess::GetCurrentProcessId()));
                FScreenshotRequest::RequestScreenshot(Filename, true, false, false, FIntRect(), true);
            }
        }
#endif
        if (Stage == 1 && Banner && GetWorld()->GetTimeSeconds() > 7)
        {
            ++Stage;
            SelectCard(5);
            SelectCard(0);
            if (GetNameSafe(Field(Field(Current,TEXT("pickerSlot_0")), TEXT("Map Data"))) != TEXT("data_overworld"))
                UE_LOG(LogTemp, Error, TEXT("Chaos failed to restore original card"));
            UE_LOG(LogTemp, Display, TEXT("TTDChaos toggled back=%s"), *GetNameSafe(Field(Field(Current,TEXT("pickerSlot_0")), TEXT("Map Data"))));
            SelectCard(5);
            ConfirmCard();
            return;
        }
        if (Stage == 2 && CurrentLayer == TEXT("UI.MapPicker.Difficulty")) { ++Stage; Event(Current,TEXT("Difficulty to Map")); }
        if (Stage == 3 && Banner && !bPicked)
        {
            UE_LOG(LogTemp, Display, TEXT("TTDChaos restored=%s"), *GetNameSafe(Field(Field(Current,TEXT("pickerSlot_0")), TEXT("Map Data"))));
            ++Stage; SelectCard(5); ConfirmCard(); return;
        }
        if (Stage == 4 && CurrentLayer == TEXT("UI.MapPicker.Difficulty")) { ++Stage; Event(Current,TEXT("ConfirmDifficulty")); }
        if (Stage == 5 && CurrentLayer == TEXT("UI.MapPicker.PreStart")) { ++Stage; Event(Current,TEXT("Start Countdown")); }
    }
#endif
    if (Picker.Get() != Current)
    {
        HideBanner();
        RestoreSlot(false);
        Picker = Current;
    }
    if (!Current || !Current->IsInViewport() || !Current->IsVisible() || Layer(Current) != TEXT("UI.MapPicker.Map"))
    {
        HideBanner();
        return;
    }
    if (!Banner)
    {
        if (bPicked) RestoreSlot();
        if (!IsLocalCoop()) ShowCards(Current);
    }
}

#if TT_ENABLE_PRACTICE
TSharedRef<SWidget> ATTDChaosManager::MakePracticePanel()
{
    const TWeakObjectPtr<ATTDChaosManager> Weak(this);
    auto Button = [Weak](FName Id, FText Label, FText Help)
    {
        return SNew(SButton)
            .Tag(FName(*(FString(TEXT("Chaos.")) + Id.ToString())))
            .IsFocusable(false)
            .HAlign(HAlign_Fill)
            .ContentPadding(FMargin(9, 1))
            .ToolTipText(Help)
            .IsEnabled_Lambda([Weak, Id]{ return Weak.IsValid() && Weak->CanDebugEffect(Id); })
            .ButtonColorAndOpacity_Lambda([Weak, Id]{
                const auto* M = Weak.Get();
                if (!M) return FLinearColor::White;
                const bool bManual = M->State.Phase == uint8(ETTDPhase::Manual);
                const bool bSelected = Id.IsNone() ? !bManual :
                    Id == TEXT("Stop") ? (bManual && M->Active.IsNone()) : M->Active == Id;
                return bSelected ? FLinearColor(2.4f,1.35f,0.36f) : FLinearColor::White;
            })
            .OnClicked_Lambda([Weak, Id]{
                if (auto* M = Weak.Get())
                {
                    UTTDSound::Menu(M->GetWorld(),TEXT("Confirm"));
                    M->DebugEffect(Id);
                }
                return FReply::Handled();
            })
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                    .HAlign(HAlign_Left)
                [
                    SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
                        .ColorAndOpacity(FLinearColor::White)
                ]
            ];
    };
    auto List = SNew(SScrollBox);
    auto Add = [&](FName Id)
    {
        const auto* H = Hint(Id, IsSolo());
        if (!H) return;
        const FString Title = Id.ToString() + TEXT("   ") + (IsRussian() ? H->TitleRu : H->TitleEn);
        List->AddSlot().Padding(0,1)[Button(Id, FText::FromString(Title), Local(H->HelpRu, H->HelpEn))];
    };
    for (FName Id : GetDefault<UTTDChaosSettings>()->TemporaryPool(false)) Add(Id);
    Add(TEXT("Z01"));
    Add(TEXT("Z02"));
    Add(TEXT("Z03"));
    Add(TEXT("Z04"));
    Add(TEXT("Z06"));
    Add(TEXT("Z07"));
    Add(TEXT("Z08"));
    Add(TEXT("Z09"));
    Add(TEXT("E01"));
    Add(TEXT("E02"));
    Add(TEXT("E03"));
    Add(TEXT("E04"));
    return SNew(SBox).WidthOverride(332).HeightOverride(680)
    [
        SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.019f,0.022f,0.029f,0.98f)).Padding(12)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)
            [
                SNew(STextBlock).Text(Local(TEXT("Эффекты Chaos"), TEXT("Chaos effects")))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).ColorAndOpacity(Paper)
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
            [
                SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",11))
                    .ColorAndOpacity(FLinearColor::White).Text_Lambda([Weak]{
                        if (!Weak.IsValid()) return FText::GetEmpty();
                        const auto* M = Weak.Get();
                        if (!M->bStarted || M->Run.bRespawning)
                            return Local(TEXT("Ожидание старта"), TEXT("Waiting for the bike"));
                        if (M->State.Phase != uint8(ETTDPhase::Manual))
                            return Local(TEXT("Автоматический выбор"), TEXT("Automatic selection"));
                        return M->Active.IsNone() ? Local(TEXT("Эффекты остановлены"), TEXT("Effects stopped"))
                            : Local(TEXT("Ручной выбор до нажатия «Авто»"), TEXT("Manual until you select Auto"));
                    })
            ]
            + SVerticalBox::Slot().FillHeight(1)[List]
            + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.6f).Padding(0,0,5,0)
                [Button(TEXT("Stop"), Local(TEXT("Остановить"),TEXT("Stop")),
                    Local(TEXT("Снять эффект и приостановить выдачу"),TEXT("Clear the effect and pause selection")))]
                + SHorizontalBox::Slot().FillWidth(1)
                [Button(NAME_None, Local(TEXT("Авто"),TEXT("Auto")),
                    Local(TEXT("Вернуться к правилам участка"),TEXT("Resume the rules for this section")))]
            ]
        ]
    ];
}
#endif

FText ATTDChaosManager::HudTitle() const
{
    const FHint* H = Hint(Active, IsSolo());
    if (!H) return State.Phase != uint8(ETTDPhase::ZoneDelay) ? Local(TEXT("Свободный заезд"),TEXT("Free ride"))
                                        : Local(TEXT("Новая зона"),TEXT("New zone"));
    FString Title = IsRussian() ? H->TitleRu : H->TitleEn;
    if (State.Phase == uint8(ETTDPhase::Manual) && UGameplayStatics::IsGamePaused(this))
        Title += TEXT("  •  F10");
    const int32 Seconds = FMath::CeilToInt(State.EndTime - ServerTime());
    if (!State.bRestarting && State.Phase == uint8(ETTDPhase::Temporary) && Seconds <= 10 && Seconds > 0)
        Title += IsRussian() ? FString::Printf(TEXT("    •    Смена через %d"), Seconds)
                             : FString::Printf(TEXT("    •    Next in %d"), Seconds);
    return FText::FromString(Title);
}

FText ATTDChaosManager::HudHelp() const
{
    const FHint* H = Hint(Active, IsSolo());
    const bool bManual = State.Phase == uint8(ETTDPhase::Manual);
    if (!H && bManual)
        return HasAuthority() ? Local(TEXT("Эффекты остановлены. F10 → Авто для возврата."),TEXT("Effects stopped. Select Auto in F10 to resume."))
                              : Local(TEXT("Хост остановил эффекты."),TEXT("The host stopped effects."));
    if (!H && State.Phase == uint8(ETTDPhase::Free) && !State.Zone.IsNone())
        return Local(TEXT("В этой зоне эффекты отключены."), TEXT("Effects are disabled in this zone."));
    if (!H)
        return State.Zone.IsNone() ? Local(TEXT("Следующий эффект после рестарта или в новой зоне."), TEXT("Next effect on restart or at the next zone."))
                                    : Local(TEXT("Через несколько секунд появится эффект зоны."), TEXT("A zone effect starts in a few seconds."));
    FString Text = IsRussian() ? H->HelpRu : H->HelpEn;
    if (!bManual && UGameplayStatics::IsGamePaused(this))
        Text += State.Zone.IsNone() ? (IsRussian() ? TEXT("\nСмена каждые 4 минуты. За 10 секунд появится отсчёт.") : TEXT("\nChanges every 4 minutes with a 10-second warning."))
                                   : (IsRussian() ? TEXT("\nЭффект действует до выезда. Смена возможна при рестарте.") : TEXT("\nActive until exit. Can change on restart."));
    return FText::FromString(Text);
}

FText ATTDChaosManager::EventStatus() const
{
    if (!HasEvent() || !Bike.IsValid() || Cue.Serial != AppliedSerial || State.bRestarting) return FText::GetEmpty();
    const float Age = FMath::Max(0.f,float(ServerTime())-Cue.Since);
    const bool Ru = IsRussian();
    if (Cue.Stage==4) return Local(TEXT("Возврат к точке"),TEXT("Returning to checkpoint"));
    if (Active==TEXT("E01"))
    {
        if (Cue.Stage==1) return Local(TEXT("Луч поднимает байк"),TEXT("Beam lift"));
        const int32 T = FMath::Max(0,FMath::CeilToInt((Cue.Stage==0 ? 2.f : 4.3f)-Age));
        if (Cue.Stage==0) return FText::FromString(Ru ? FString::Printf(TEXT("До захвата   %d с"),T) : FString::Printf(TEXT("Beam in   %d s"),T));
        return FText::FromString(Ru ? FString::Printf(TEXT("Новый заход   %d с"),T) : FString::Printf(TEXT("Next pass   %d s"),T));
    }
    if (Active==TEXT("E02"))
        return FText::FromString(Ru ? FString::Printf(TEXT("Вода   %d%%   %s"), Cue.Level,
            Cue.Stage==1 ? (Ru?TEXT("Плавнее!"):TEXT("Easy!")) : TEXT("")) : FString::Printf(TEXT("Water   %d%%   %s"), Cue.Level,
            Cue.Stage==1 ? (Ru?TEXT("Плавнее!"):TEXT("Easy!")) : TEXT("")));
    if (Active==TEXT("E03"))
    {
        if (Cue.Stage==2)
            return FText::FromString(Ru ? FString::Printf(TEXT("Новый пузырь   %d с"),FMath::Max(0,FMath::CeilToInt(3.5f-Age))) : FString::Printf(TEXT("Reforming   %d s"),FMath::Max(0,FMath::CeilToInt(3.5f-Age))));
        return Cue.Stage==1 ? Local(TEXT("Отскок!"),TEXT("Bounce!")) : Local(TEXT("Оболочка цела"),TEXT("Bubble intact"));
    }
    const float Gap = float(Bike->GetActorLocation().Z)-29.f-TTDChaosEvents::LavaZ(float(Cue.Mark.Z),Age,Cue.Value);
    if (Gap <= 0.f) return Local(TEXT("Прыгайте!"), TEXT("Jump!"));
    const float Metres = FMath::Max(Gap, 10.f) / 100.f;
    return FText::FromString(Ru ? FString::Printf(TEXT("До лавы   %.1f м"),Metres) : FString::Printf(TEXT("Lava   %.1f m"),Metres));
}

void ATTDChaosManager::CreateHUD()
{
    auto* VP = GetWorld()->GetGameViewport();
    if (!VP) return;
    EffectFont = NewObject<UFont>(this);
    EffectFont->FontCacheType = EFontCacheType::Runtime;
    auto& Typeface = EffectFont->GetMutableInternalCompositeFont().DefaultTypeface;
    auto MakeStyle = [&](FName Weight, const TCHAR* Face, int32 Size, int32 Outline)
    {
        auto* Asset = LoadObject<UFontFace>(nullptr,Face);
        if (Asset) Typeface.Fonts.Emplace_GetRef(Weight).Font = FFontData(Asset);
        FSlateFontInfo Font = Asset ? FSlateFontInfo(EffectFont.Get(),Size,Weight)
                                    : FCoreStyle::GetDefaultFontStyle("Bold",Size);
        Font.OutlineSettings.OutlineSize = Outline;
        Font.OutlineSettings.OutlineColor = FLinearColor(.025f,.017f,.012f,1.f);
        return Font;
    };
    const auto TitleFont = MakeStyle(TEXT("ExtraBold"),TEXT("/Game/content3_MP/Font_Arabic/Rubik-ExtraBold.Rubik-ExtraBold"),32,3);
    const auto HelpFont = MakeStyle(TEXT("Medium"),TEXT("/Game/content3_MP/Font_Arabic/Rubik-Medium.Rubik-Medium"),17,2);
    const auto StatusFont = MakeStyle(TEXT("Bold"),TEXT("/Game/content3_MP/Font_Arabic/Rubik-Bold.Rubik-Bold"),20,2);
    const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255,209,94));
    const FLinearColor Cream = FLinearColor::FromSRGBColor(FColor(255,249,227));
    HUD = SNew(SOverlay).Visibility_Lambda([this]{
#if TT_ENABLE_PRACTICE
        auto* Practice = GetWorld()->GetSubsystem<UPracticeWorld>();
        if (Practice && Practice->Menu) return EVisibility::Collapsed;
#endif
        return EVisibility::HitTestInvisible;
    })
        + SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Left).Padding(40,38,0,0)
        [
            SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(.012f,.008f,.009f,.46f))
            .Padding(FMargin(9,4)).Visibility_Lambda([this]{
                return Active==TEXT("T09") && !UGameplayStatics::IsGamePaused(this)
                    ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
            })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)
                [
                    SNew(SBox).WidthOverride(9).HeightOverride(9)
                    [SNew(SBorder).BorderImage(White()).BorderBackgroundColor_Lambda([this]{
                        return FSlateColor(FLinearColor(1.f,.045f,.017f,FMath::Frac(ServerTime())<.7 ? 1.f : .32f));
                    })]
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",13)).ColorAndOpacity(Paper)
                    .Text(FText::FromString(TEXT("REC")))]
            ]
        ]
        + SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(0,48,0,0)
        [
            SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",44))
                .ColorAndOpacity(FLinearColor(1.f,.63f,.04f)).ShadowColorAndOpacity(Ink).ShadowOffset(FVector2D(3,3))
                .Text(FText::FromString(TEXT("!"))).Visibility_Lambda([this]{
                    const auto* FX = GetWorld()->GetSubsystem<UTTDRideFX>();
                    return Active==TEXT("T06") && FX && FX->JumpPrompt() && !State.bRestarting
                        ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                })
        ]
        + SOverlay::Slot().VAlign(VAlign_Center).HAlign(HAlign_Center)
        [
            SAssignNew(Badge,SVerticalBox)
            .RenderTransformPivot(FVector2D(.5,.5))
            .RenderTransform_Lambda([this]() -> TOptional<FSlateRenderTransform>
            {
                if (!Badge || !HUD) return {};
                const FVector2D Screen = HUD->GetCachedGeometry().GetLocalSize();
                if (Screen.X<1 || Screen.Y<1) return {};
                const FVector2D Content = Badge->GetDesiredSize();
                const float Age = float(ServerTime()-RevealUntil+6.);
                const float Travel = Active.IsNone() ? 1.f : FMath::SmoothStep(1.55f,2.25f,Age);
                const float Unit = FMath::Clamp(float(FMath::Min(Screen.X/1280.,Screen.Y/720.)),.5f,1.8f);
                const float Scale = Unit*FMath::Lerp(1.f,.74f,Travel);
                const FVector2D Dock((Screen.X-Content.X*Scale)*.5-32.*Unit,
                                    (Content.Y*Scale-Screen.Y)*.5+30.*Unit);
                const FVector2D Offset = FMath::Lerp(FVector2D(0,-Screen.Y*.125),Dock,double(Travel));
                return FSlateRenderTransform(FScale2f(Scale),FVector2f(Offset));
            })
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(STextBlock).Font(TitleFont).ColorAndOpacity(Gold)
                    .ShadowColorAndOpacity(Ink).ShadowOffset(FVector2D(0,3))
                    .Justification(ETextJustify::Center).WrapTextAt(570)
                    .Text_UObject(this,&ATTDChaosManager::HudTitle)
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(SVerticalBox).Visibility_Lambda([this]{
                    return HasEvent() && Cue.Serial==AppliedSerial && !State.bRestarting ?
                        EVisibility::HitTestInvisible : EVisibility::Collapsed;
                })
                + SVerticalBox::Slot().AutoHeight().Padding(0,3).HAlign(HAlign_Center)
                [
                    SNew(STextBlock).Font(StatusFont).ColorAndOpacity(Cream)
                        .WrapTextAt(520).Justification(ETextJustify::Center)
                        .Text_UObject(this,&ATTDChaosManager::EventStatus)
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [
                    SNew(SBox).HeightOverride(9).WidthOverride(340)
                    [
                        SNew(SProgressBar).BorderPadding(FVector2D::ZeroVector)
                        .Percent_Lambda([this]() -> TOptional<float> { return EventFraction(); })
                        .FillColorAndOpacity_Lambda([this]() -> FSlateColor {
                            if (Active==TEXT("E04") || (Active==TEXT("E02") && Cue.Level<30))
                                return FLinearColor(1.f,.19f,.045f);
                            if (Active==TEXT("E02")) return FLinearColor(.055f,.64f,.95f);
                            if (Active==TEXT("E01")) return FLinearColor(.07f,.84f,.47f);
                            return FLinearColor(.78f,.36f,.93f);
                        })
                    ]
                ]
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(STextBlock).Font(HelpFont).ColorAndOpacity(Cream).Margin(FMargin(0,6,0,0))
                    .Justification(ETextJustify::Center).WrapTextAt(500)
                    .Visibility_Lambda([this]{
                        return ServerTime()<RevealUntil || UGameplayStatics::IsGamePaused(this)
                            ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                    })
                    .Text_UObject(this,&ATTDChaosManager::HudHelp)
            ]
        ];
    VP->AddViewportWidgetContent(HUD.ToSharedRef(), 1);
}
