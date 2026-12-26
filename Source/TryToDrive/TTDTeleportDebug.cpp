#include "TTDTeleportDebug.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Slate/SceneViewport.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SWidget.h"
#include "Widgets/Text/STextBlock.h"

#include "UObject/StructOnScope.h"

class FPracticeInputProcessor : public IInputProcessor
{
  public:
    explicit FPracticeInputProcessor(TWeakObjectPtr<UWorld> InWorld) : WorldPtr(MoveTemp(InWorld))
    {
    }

    virtual void Tick(const float DeltaTime, FSlateApplication &SlateApp, TSharedRef<ICursor> Cursor) override
    {
    }

    virtual bool HandleKeyDownEvent(FSlateApplication &SlateApp, const FKeyEvent &InKeyEvent) override
    {
#if TT_ENABLE_PRACTICE
        UWorld *World = WorldPtr.Get();
        if (!World || !World->IsGameWorld())
        {
            return false;
        }
        const FKey Key = InKeyEvent.GetKey();

        if (Key == EKeys::Escape)
        {
            UPracticeWorld *Subsystem = World->GetSubsystem<UPracticeWorld>();
            if (Subsystem && Subsystem->Menu.IsValid())
            {
                Subsystem->Close();
                return true;
            }
            return false;
        }

        if (Key != EKeys::F10)
        {
            return false;
        }

        if (InKeyEvent.IsRepeat())
        {
            return false;
        }

        if (World->GetNetMode() != NM_ListenServer && World->GetNetMode() != NM_Standalone)
            return false;
        APlayerController *PC = World->GetFirstPlayerController();
        if (!PC || !PC->IsLocalController())
        {
            return false;
        }

        UPracticeWorld *Subsystem = World->GetSubsystem<UPracticeWorld>();
        if (!Subsystem || !Subsystem->Bike.IsValid())
        {
            return false;
        }

        UGameViewportClient *Viewport = World->GetGameViewport();
        if (!Subsystem->Menu.IsValid() && (!Viewport || !Viewport->Viewport || !Viewport->Viewport->HasFocus()))
            return false;
        Subsystem->Toggle();
        return true;
#else
        return false;
#endif
    }

  private:
    TWeakObjectPtr<UWorld> WorldPtr;
};

void UPracticeWorld::Initialize(FSubsystemCollectionBase &Collection)
{
    Super::Initialize(Collection);
    PendingKey = NAME_None;
    Serial = 0;
    Deadline = 0.0;
    SpawnHandle = FDelegateHandle();
#if TT_ENABLE_PRACTICE
    UWorld *World = GetWorld();
    if (World && World->IsGameWorld())
    {
        SpawnHandle = World->AddOnActorSpawnedHandler(
            FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor *Spawned) { Capture(Spawned); }));
    }
#endif
}

void UPracticeWorld::Deinitialize()
{
#if TT_ENABLE_PRACTICE
    if (UWorld *World = GetWorld())
    {
        if (SpawnHandle.IsValid())
        {
            World->RemoveOnActorSpawnedHandler(SpawnHandle);
        }
        if (AckTimer.IsValid())
        {
            World->GetTimerManager().ClearTimer(AckTimer);
        }
        World->GetTimerManager().ClearTimer(TuningTimer);
        RestoreInputRates();
        if (Keys.IsValid())
        {
            if (FSlateApplication::IsInitialized())
            {
                FSlateApplication::Get().UnregisterInputPreProcessor(Keys);
            }
            Keys.Reset();
        }
    }
    else
    {
        Keys.Reset();
    }

#endif
    Close();
    SpawnHandle = FDelegateHandle();
    AckTimer.Invalidate();
    Super::Deinitialize();
}

void UPracticeWorld::OnWorldBeginPlay(UWorld &InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
#if TT_ENABLE_PRACTICE
    if (!InWorld.IsGameWorld())
    {
        return;
    }

    for (TActorIterator<AActor> It(&InWorld); It; ++It)
    {
        Capture(*It);
        if (Bike.IsValid())
            break;
    }
    if (InWorld.GetNetMode() == NM_ListenServer || InWorld.GetNetMode() == NM_Standalone)
    {
        if (FSlateApplication::IsInitialized())
        {
            Keys = MakeShared<FPracticeInputProcessor>(TWeakObjectPtr<UWorld>(&InWorld));
            FSlateApplication::Get().RegisterInputPreProcessor(Keys);
        }
    }
#endif
}

void UPracticeWorld::Capture(AActor *Actor)
{
#if TT_ENABLE_PRACTICE
    if (!Actor)
    {
        return;
    }
    if (Bike.IsValid())
    {
        return;
    }
    UWorld *World = GetWorld();
    if (!World || !World->IsGameWorld())
    {
        return;
    }
    UClass *ActorClass = Actor->GetClass();
    if (!ActorClass)
    {
        return;
    }

    bool bMatch = false;
    for (UClass *Cursor = ActorClass; Cursor; Cursor = Cursor->GetSuperClass())
    {
        if (Cursor->GetFName() == FName(TEXT("player_bike_C")))
        {
            bMatch = true;
            break;
        }
    }
    if (bMatch)
    {
        Bike = Actor;
        Start = Actor->GetActorTransform();
    }
#endif
}

#if TT_ENABLE_PRACTICE

namespace PracticeUI
{
static bool NaturalLess(const FString &A, const FString &B)
{
    int32 IA = 0, IB = 0;
    const int32 LA = A.Len(), LB = B.Len();
    while (IA < LA && IB < LB)
    {
        const TCHAR CA = A[IA];
        const TCHAR CB = B[IB];
        const bool DA = FChar::IsDigit(CA);
        const bool DB = FChar::IsDigit(CB);
        if (DA && DB)
        {
            int32 SA = IA, SB = IB;
            while (IA < LA && FChar::IsDigit(A[IA]))
            {
                ++IA;
            }
            while (IB < LB && FChar::IsDigit(B[IB]))
            {
                ++IB;
            }
            FString NA = A.Mid(SA, IA - SA);
            FString NB = B.Mid(SB, IB - SB);
            NA.RemoveFromStart(TEXT("0"), ESearchCase::CaseSensitive);
            NB.RemoveFromStart(TEXT("0"), ESearchCase::CaseSensitive);
            if (NA.Len() != NB.Len())
            {
                return NA.Len() < NB.Len();
            }
            const int32 Cmp = NA.Compare(NB, ESearchCase::CaseSensitive);
            if (Cmp != 0)
            {
                return Cmp < 0;
            }
        }
        else
        {
            if (CA != CB)
            {
                return CA < CB;
            }
            ++IA;
            ++IB;
        }
    }
    return LA - IA < LB - IB;
}

} // namespace PracticeUI
void UPracticeWorld::Toggle()
{
    if (Menu.IsValid())
    {
        Close();
        return;
    }
    UWorld *W = GetWorld();
    if (!W)
        return;
    ENetMode NM = W->GetNetMode();
    if (NM == NM_Client || NM == NM_DedicatedServer)
        return;
    APlayerController *PC = W->GetFirstPlayerController();
    if (!PC || !PC->IsLocalController() || PC->bShowMouseCursor)
        return;
    if (!W->GetGameViewport())
        return;

    struct FItem
    {
        FString Key;
        TWeakObjectPtr<AActor> Actor;
    };
    TArray<FItem> Items;
    for (TActorIterator<AActor> It(W); It; ++It)
    {
        AActor *A = *It;
        if (!A)
            continue;
        bool bMatch = false;
        for (UClass *C = A->GetClass(); C; C = C->GetSuperClass())
        {
            if (C->GetFName() == FName(TEXT("Checkpoint_C")))
            {
                bMatch = true;
                break;
            }
        }
        if (!bMatch)
            continue;
        FNameProperty *P = FindFProperty<FNameProperty>(A->GetClass(), TEXT("Key"));
        if (!P)
            continue;
        FItem Item;
        Item.Key = P->GetPropertyValue_InContainer(A).ToString();
        Item.Actor = A;
        Items.Add(Item);
    }
    Items.Sort([](const FItem &A, const FItem &B) { return PracticeUI::NaturalLess(A.Key, B.Key); });

    TWeakObjectPtr<UPracticeWorld> WeakSelf = this;
    TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
    Scroll->AddSlot()[SNew(SButton).OnClicked_Lambda([WeakSelf]() {
        if (UPracticeWorld *S = WeakSelf.Get())
            S->Jump(TWeakObjectPtr<AActor>(), true);
        return FReply::Handled();
    })[SNew(STextBlock).Text(FText::FromString(TEXT("Start")))]];
    for (const FItem &Item : Items)
    {
        TWeakObjectPtr<AActor> WA = Item.Actor;
        Scroll->AddSlot()[SNew(SButton).OnClicked_Lambda([WeakSelf, WA]() {
            if (UPracticeWorld *S = WeakSelf.Get())
                S->Jump(WA, false);
            return FReply::Handled();
        })[SNew(STextBlock).Text(FText::FromString(Item.Key))]];
    }
    Menu = SNew(SBorder)
               .BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.02f, 0.7f))
               .HAlign(HAlign_Center)
               .VAlign(VAlign_Center)[SNew(SBox).WidthOverride(330).HeightOverride(480)[Scroll]];
    Menu = WithTuningPanel(Menu.ToSharedRef());
    W->GetGameViewport()->AddViewportWidgetContent(Menu.ToSharedRef(), 100);
    PC->bShowMouseCursor = true;
    FInputModeGameAndUI Mode;
    PC->SetInputMode(Mode);
}
static bool PracticeSave(AActor *Bike, FName Key, bool bSaveHost)
{
    if (!Bike)
    {
        return false;
    }

    UActorComponent *Comp = nullptr;
    for (UActorComponent *C : Bike->GetComponents())
    {
        if (C && C->GetClass()->GetName() == TEXT("restartSystem_C"))
        {
            Comp = C;
            break;
        }
    }
    if (!Comp)
    {
        return false;
    }

    FNameProperty *CheckpointProp = FindFProperty<FNameProperty>(Comp->GetClass(), TEXT("Checkpoint Key"));
    if (!CheckpointProp)
    {
        return false;
    }

    if (CheckpointProp->GetPropertyValue_InContainer(Comp) == Key)
    {
        return true;
    }

    UFunction *SetFn = Comp->FindFunction(TEXT("Set Checkpoint Key"));
    if (!SetFn)
    {
        return false;
    }

    FNameProperty *NewKeyProp = FindFProperty<FNameProperty>(SetFn, TEXT("New Key"));
    FBoolProperty *NotifyProp = FindFProperty<FBoolProperty>(SetFn, TEXT("Notify"));
    if (!NewKeyProp || !NotifyProp)
    {
        return false;
    }

    UClass *LibClass = LoadClass<UObject>(nullptr, TEXT("/Game/content0/scripts/base/SavDataLib.SavDataLib_C"));
    if (!LibClass)
    {
        return false;
    }

    UFunction *PushFn = LibClass->FindFunctionByName(TEXT("Push Sav"));
    if (!PushFn)
    {
        return false;
    }

    FObjectProperty *WorldCtxProp = FindFProperty<FObjectProperty>(PushFn, TEXT("__WorldContext"));
    FBoolProperty *HostOnlyProp = FindFProperty<FBoolProperty>(PushFn, TEXT("Host Only"));
    FByteProperty *SavTypeByteProp = FindFProperty<FByteProperty>(PushFn, TEXT("SavType"));
    FEnumProperty *SavTypeEnumProp = FindFProperty<FEnumProperty>(PushFn, TEXT("SavType"));
    if (!WorldCtxProp || !HostOnlyProp || (!SavTypeByteProp && !SavTypeEnumProp))
    {
        return false;
    }

    UEnum *SavEnum = SavTypeByteProp ? SavTypeByteProp->GetIntPropertyEnum() : SavTypeEnumProp->GetEnum();
    if (!SavEnum)
    {
        return false;
    }
    int64 EnumVal = SavEnum->GetValueByNameString(TEXT("NewEnumerator1"));
    if (EnumVal == INDEX_NONE)
    {
        return false;
    }

    FStructOnScope SetParams(SetFn);
    uint8 *SetBuf = SetParams.GetStructMemory();
    NewKeyProp->SetPropertyValue_InContainer(SetBuf, Key);
    NotifyProp->SetPropertyValue_InContainer(SetBuf, false);
    Comp->ProcessEvent(SetFn, SetBuf);

    if (CheckpointProp->GetPropertyValue_InContainer(Comp) != Key)
    {
        return false;
    }

    if (!bSaveHost || Bike->GetNetMode() == NM_Client)
        return true;
    FStructOnScope PushParams(PushFn);
    uint8 *PushBuf = PushParams.GetStructMemory();
    WorldCtxProp->SetPropertyValue_InContainer(PushBuf, Bike);
    HostOnlyProp->SetPropertyValue_InContainer(PushBuf, true);
    if (SavTypeByteProp)
    {
        uint8 *Ptr = SavTypeByteProp->ContainerPtrToValuePtr<uint8>(PushBuf);
        *Ptr = static_cast<uint8>(EnumVal);
    }
    else
    {
        void *Ptr = SavTypeEnumProp->ContainerPtrToValuePtr<void>(PushBuf);
        SavTypeEnumProp->GetUnderlyingProperty()->SetIntPropertyValue(Ptr, EnumVal);
    }
    LibClass->GetDefaultObject()->ProcessEvent(PushFn, PushBuf);

    return CheckpointProp->GetPropertyValue_InContainer(Comp) == Key;
}
static USceneComponent *PracticeStart(UWorld *W)
{
    if (!W)
        return nullptr;
    for (TActorIterator<AActor> It(W); It; ++It)
    {
        AActor *A = *It;
        if (!A || A->GetClass()->GetFName() != FName(TEXT("Checkpoint_C")))
            continue;
        bool bHas = A->ActorHasTag(FName("checkpoint_start"));
        if (!bHas)
        {
            for (TFieldIterator<FNameProperty> PIt(A->GetClass()); PIt; ++PIt)
            {
                if (PIt->GetFName() == FName("Key") &&
                    PIt->GetPropertyValue_InContainer(A) == FName("checkpoint_start"))
                {
                    bHas = true;
                    break;
                }
            }
        }
        if (!bHas)
            continue;
        for (TFieldIterator<FObjectPropertyBase> OIt(A->GetClass()); OIt; ++OIt)
        {
            if (OIt->GetFName() == FName("bike projection") &&
                OIt->PropertyClass->IsChildOf(USceneComponent::StaticClass()))
                return Cast<USceneComponent>(OIt->GetObjectPropertyValue_InContainer(A));
        }
    }
    return nullptr;
}
void UPracticeWorld::Jump(TWeakObjectPtr<AActor> Point, bool bStart)
{
    if (AckTimer.IsValid() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client ||
        GetWorld()->GetNetMode() == NM_DedicatedServer || !Bike.IsValid())
        return;
    if (!Start.IsValid())
        return;
    FTransform Dest;
    if (bStart)
    {
        USceneComponent *StartPoint = PracticeStart(GetWorld());
        if (!StartPoint)
            return;
        Dest = StartPoint->GetComponentTransform();
        Point = StartPoint->GetOwner();
    }
    else
    {
        if (!Point.IsValid() || Point->GetWorld() != GetWorld())
            return;
        FObjectPropertyBase *P = FindFProperty<FObjectPropertyBase>(Point->GetClass(), TEXT("bike projection"));
        USceneComponent *C = nullptr;
        if (P)
            C = Cast<USceneComponent>(P->GetObjectPropertyValue_InContainer(Point.Get()));
        if (!C)
        {
            TArray<USceneComponent *> Comps;
            Point->GetComponents(Comps);
            for (USceneComponent *X : Comps)
            {
                if (X && X->GetFName() == FName(TEXT("bike projection")))
                {
                    C = X;
                    break;
                }
            }
        }
        if (!C || !C->GetWorld())
            return;
        Dest = C->GetComponentTransform();
    }
    Dest.SetScale3D(Bike->GetActorScale3D());
    if (!Point.IsValid())
        return;
    FNameProperty *K = FindFProperty<FNameProperty>(Point->GetClass(), TEXT("Key"));
    if (!K)
        return;
    PendingKey = K->GetPropertyValue_InContainer(Point.Get());
    if (PendingKey.IsNone())
        return;
    Pending = Dest;
    Close();
    Attempt();
}

void UPracticeWorld::Close()
{
    StopRepeat();
    if (!Menu.IsValid())
        return;
    if (GetWorld() && GetWorld()->GetGameViewport())
        GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Menu.ToSharedRef());
    Menu.Reset();
    if (APlayerController *PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
        PC->bShowMouseCursor = false;
        PC->SetInputMode(FInputModeGameOnly());
    }
}

#else

void UPracticeWorld::Toggle()
{
}
void UPracticeWorld::Close()
{
}
void UPracticeWorld::Jump(TWeakObjectPtr<AActor> Point, bool bStart)
{
}

#endif

APracticeLink::APracticeLink()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    SetCanBeDamaged(false);
    SetNetUpdateFrequency(20.f);
    USceneComponent *Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    if (Root)
    {
        SetRootComponent(Root);
    }
}

void APracticeLink::Arm_Implementation(int32 Id)
{
#if TT_ENABLE_PRACTICE
    UWorld *W = GetWorld();
    UPracticeWorld *Sub = W ? W->GetSubsystem<UPracticeWorld>() : nullptr;
    if (!Sub || !Sub->Bike.IsValid())
        return;
    Ack = Id;
    if (Id != 0)
    {
        Ready(Id);
    }
#endif
}

void APracticeLink::Ready_Implementation(int32 Id)
{
#if TT_ENABLE_PRACTICE
    UPracticeWorld *Sub = GetWorld()->GetSubsystem<UPracticeWorld>();
    if (Sub && Id == Sub->Serial && FPlatformTime::Seconds() <= Sub->Deadline)
        Ack = Id;
#endif
}

void APracticeLink::MovePractice_Implementation(FTransform Dest, FName Key)
{
#if TT_ENABLE_PRACTICE
    UWorld *W = GetWorld();
    UPracticeWorld *Sub = W ? W->GetSubsystem<UPracticeWorld>() : nullptr;
    if (Sub)
    {
        Sub->PendingKey = Key;
        Sub->Apply(Dest);
    }
#endif
}

#if TT_ENABLE_PRACTICE
void UPracticeWorld::Attempt()
{
    UWorld *W = GetWorld();
    if (!W || (W->GetNetMode() != NM_Standalone && W->GetNetMode() != NM_ListenServer))
        return;
    ++Serial;
    Deadline = FPlatformTime::Seconds() + 2.0;
    for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController *PC = It->Get();
        if (!PC || PC->IsLocalController())
            continue;
        TWeakObjectPtr<APracticeLink> &L = Links.FindOrAdd(PC);
        if (!L.IsValid())
        {
            FActorSpawnParameters P;
            P.Owner = PC;
            L = W->SpawnActor<APracticeLink>(APracticeLink::StaticClass(), Pending, P);
        }
        if (APracticeLink *Link = L.Get())
            Link->Ack = 0;
        if (APracticeLink *Link = L.Get())
            Link->Arm(Serial);
    }
    W->GetTimerManager().SetTimer(AckTimer, this, &UPracticeWorld::Commit, 0.05f, true);
    Commit();
}

void UPracticeWorld::Commit()
{
    UWorld *W = GetWorld();
    if (!W)
        return;
    const double Now = FPlatformTime::Seconds();
    if (Now > Deadline)
    {
        W->GetTimerManager().ClearTimer(AckTimer);
        return;
    }
    for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController *PC = It->Get();
        if (!PC || PC->IsLocalController())
            continue;
        TWeakObjectPtr<APracticeLink> *LP = Links.Find(PC);
        APracticeLink *Link = LP ? LP->Get() : nullptr;
        if (!Link || Link->Ack != Serial)
            return;
    }
    W->GetTimerManager().ClearTimer(AckTimer);

    Apply(Pending);
    for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController *PC = It->Get();
        if (!PC || PC->IsLocalController())
            continue;
        TWeakObjectPtr<APracticeLink> *LP = Links.Find(PC);
        if (APracticeLink *Link = LP ? LP->Get() : nullptr)
            Link->MovePractice(Pending, PendingKey);
    }
}
#else
void UPracticeWorld::Attempt()
{
}
void UPracticeWorld::Commit()
{
}
#endif
void UPracticeWorld::Apply(const FTransform &Dest)
{
#if TT_ENABLE_PRACTICE
    if (!Bike.IsValid())
    {
        return;
    }

    AActor *Target = Bike.Get();
    if (!Target)
    {
        return;
    }

    if (UPrimitiveComponent *Root = Cast<UPrimitiveComponent>(Target->GetRootComponent()))
    {
        if (Root->IsSimulatingPhysics())
        {
            Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        }
    }

    if (!Target->SetActorTransform(Dest, false, nullptr, ETeleportType::TeleportPhysics))
        return;
    if (!PracticeSave(Target, PendingKey, Target->GetNetMode() != NM_Client))
        UE_LOG(LogTemp, Warning, TEXT("F10: checkpoint update failed"));

    if (Target->GetNetMode() != NM_Client)
    {
        Target->ForceNetUpdate();
    }
#endif
}
