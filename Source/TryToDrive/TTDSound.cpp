#include "TTDSound.h"
#include "TTDRideFX.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"

namespace TTDAudio
{
struct FLayer
{
    FName Clip;
    float Volume;
    float Pitch;
};

const TMap<FName,TArray<FLayer>>& Bank()
{
    static const TMap<FName,TArray<FLayer>> Data = {
        {TEXT("T01"), {{TEXT("Snap"), 0.48f, 1.34f}, {TEXT("Ratchet"), 0.23f, 0.84f}}},
        {TEXT("T02"), {{TEXT("Snap"), 0.4f, 1.63f}, {TEXT("Rush"), 0.19f, 1.55f}}},
        {TEXT("T04"), {{TEXT("Ratchet"), 0.27f, 0.68f}, {TEXT("Boing"), 0.17f, 0.77f}}},
        {TEXT("T05"), {{TEXT("Wheel1"), 0.3f, 1.32f}, {TEXT("Snap"), 0.38f, 1.17f}}},
        {TEXT("T06"), {{TEXT("Rush"), 0.18f, 1.47f}, {TEXT("Snap"), 0.34f, 0.83f}}},
        {TEXT("T07"), {{TEXT("Rush"), 0.17f, 0.78f}, {TEXT("Pop"), 0.13f, 1.32f}}},
        {TEXT("T08"), {{TEXT("Steam"), 0.21f, 1.38f}, {TEXT("Rush"), 0.15f, 1.82f}}},
        {TEXT("T09"), {{TEXT("Ratchet"), 0.4f, 1.06f}}},
        {TEXT("T10"), {{TEXT("Rush"), 0.19f, 0.56f}, {TEXT("Steam"), 0.16f, 0.71f}}},
        {TEXT("T11"), {{TEXT("Snap"), 0.46f, 0.75f}, {TEXT("Steam"), 0.12f, 0.5f}}},
        {TEXT("T12"), {{TEXT("Thud"), 0.26f, 1.4f}, {TEXT("Steam"), 0.11f, 1.6f}}},
        {TEXT("Z01"), {{TEXT("Boing"), 0.24f, 0.84f}, {TEXT("Wheel1"), 0.27f, 1.11f}}},
        {TEXT("Z02"), {{TEXT("Boing"), 0.25f, 0.63f}, {TEXT("Wheel2"), 0.29f, 0.89f}}},
        {TEXT("Z03"), {{TEXT("Ratchet"), 0.33f, 0.55f}, {TEXT("Steam"), 0.21f, 0.82f}}},
        {TEXT("Z04"), {{TEXT("Ratchet"), 0.26f, 1.59f}, {TEXT("Thud"), 0.24f, 1.14f}}},
        {TEXT("Z06"), {{TEXT("Wheel2"), 0.33f, 0.8f}, {TEXT("Boing"), 0.16f, 1.14f}}},
        {TEXT("Z07"), {{TEXT("Pop"), 0.24f, 0.89f}, {TEXT("Boing"), 0.2f, 0.95f}}},
        {TEXT("Z08"), {{TEXT("Steam"), 0.2f, 0.89f}, {TEXT("Thud"), 0.21f, 1.54f}}},
        {TEXT("Z09"), {{TEXT("Rush"), 0.23f, 0.68f}, {TEXT("Thud"), 0.17f, 0.56f}}},
        {TEXT("E01"), {{TEXT("Tractor"), 0.2f, 1.1f}}},
        {TEXT("E02"), {{TEXT("Splash"), 0.34f, 0.96f}, {TEXT("Pop"), 0.12f, 1.37f}}},
        {TEXT("E03"), {{TEXT("RubberC"), 0.30f, 0.85f}, {TEXT("Rush"), 0.12f, 1.5f}}},
        {TEXT("E04"), {{TEXT("Simmer"), 0.34f, 0.88f}, {TEXT("Steam"), 0.18f, 0.53f}}},
        {TEXT("Navigate"), {{TEXT("Key1"), 0.37f, 1.12f}}},
        {TEXT("Confirm"), {{TEXT("Key2"), 0.5f, 1.04f}}},
        {TEXT("Back"), {{TEXT("Key3"), 0.43f, 0.88f}}},
        {TEXT("Tick"), {{TEXT("Key4"), 0.29f, 1.21f}}},
        {TEXT("Apply"), {{TEXT("Key5"), 0.51f, 1.08f}}},
        {TEXT("Close"), {{TEXT("Snap"), 0.26f, 0.86f}}},
        {TEXT("Lift"), {{TEXT("Tractor"), 0.29f, 0.68f}, {TEXT("Rush"), 0.17f, 1.19f}}},
        {TEXT("Scan"), {{TEXT("Tractor"), 0.15f, 1.35f}}},
        {TEXT("Splash"), {{TEXT("Splash"), 0.24f, 1.19f}}},
        {TEXT("Fail"), {{TEXT("Thud"), 0.33f, 0.81f}, {TEXT("Steam"), 0.18f, 0.74f}}},
        {TEXT("Bounce"), {{TEXT("RubberA"), 0.43f, 1.f}}},
        {TEXT("BounceB"), {{TEXT("RubberB"), 0.40f, 1.f}}},
        {TEXT("BounceC"), {{TEXT("RubberC"), 0.43f, 1.f}}},
        {TEXT("Burst"), {{TEXT("RubberRip"), 0.48f, 1.f}}},
        {TEXT("Inflate"), {{TEXT("Rush"), 0.16f, 1.36f}, {TEXT("RubberB"), 0.24f, 0.75f}}},
        {TEXT("Warning"), {{TEXT("Simmer"), 0.26f, 1.43f}, {TEXT("Steam"), 0.23f, 1.13f}}},
        {TEXT("Impact"), {{TEXT("Thud"), 0.42f, 0.84f}, {TEXT("Steam"), 0.22f, 1.24f}}},
    };
    return Data;
}

USoundBase* Load(FName Clip)
{
    const FString Name = Clip.ToString();
    FString Path;
    if (Name.Len() == 4 && Name.StartsWith(TEXT("Key")) && Name[3] >= TEXT('1') && Name[3] <= TEXT('5'))
        Path = TEXT("/Game/content3_MP/Sound_Music/Zvuki_Menu_Knopki/Zvukmenuknopka") + Name.Right(1);
    else if (Name == TEXT("Wheel1") || Name == TEXT("Wheel2"))
        Path = TEXT("/Game/content3_MP/Sound_Music/player/sfx_bike_wheel_0") + Name.Right(1);
    else
        Path = TEXT("/Game/content0/sounds/Feedback/sfx_ttd_") + Name;
    return LoadObject<USoundBase>(nullptr, *(Path + TEXT(".") + FPaths::GetCleanFilename(Path)));
}

USoundClass* Bus()
{
    return LoadObject<USoundClass>(nullptr, TEXT("/Game/content0/data/audio/sound_effects.sound_effects"));
}

UAudioComponent* Start(UWorld* World, USoundBase* Sound, USoundClass* Bus, float Gain, float Pitch, bool UI)
{
    if (!World || !Sound || !Bus || World->GetNetMode()==NM_DedicatedServer) return nullptr;
    UAudioComponent* Audio = UGameplayStatics::CreateSound2D(World,Sound,Gain,Pitch,0.f,nullptr,false,true);
    if (!Audio) return nullptr;
    Audio->SoundClassOverride = Bus;
    Audio->SetUISound(UI);
    Audio->Play();
    return Audio;
}

FName Reaction(FName Id, int32 Previous, int32 Stage)
{
    if (Previous < 0 || Previous == Stage) return NAME_None;
    if (Id == TEXT("E01"))
    {
        if (Stage == 1) return TEXT("Lift");
        if (Stage == 0) return TEXT("Scan");
    }
    else if (Id == TEXT("E02"))
    {
        if (Stage == 1) return TEXT("Splash");
        if (Stage == 4) return TEXT("Fail");
    }
    else if (Id == TEXT("E03"))
    {
        if (Stage == 1) return TEXT("Bounce");
        if (Stage == 2) return TEXT("Burst");
        if (Stage == 0 && Previous == 2) return TEXT("Inflate");
    }
    else if (Id == TEXT("E04") && Stage == 4) return TEXT("Fail");
    return NAME_None;
}
}

UTTDSound* UTTDSound::Get(UWorld* World)
{
    return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer
        ? World->GetSubsystem<UTTDSound>() : nullptr;
}

void UTTDSound::Menu(UWorld* World, FName Cue)
{
    if (auto* S = Get(World)) S->Play(Cue,true,Cue == TEXT("Tick") ? .085 : .055);
}

void UTTDSound::Prepare(bool bMenuOnly)
{
    if (!GetWorld()->AllowAudioPlayback()) return;
    if (!EffectsBus) EffectsBus = TTDAudio::Bus();
    for (const auto& Pair : TTDAudio::Bank())
        for (const auto& Layer : Pair.Value)
        {
            if (Samples.Contains(Layer.Clip) || (bMenuOnly && !Layer.Clip.ToString().StartsWith(TEXT("Key")))) continue;
            if (auto* Wave = TTDAudio::Load(Layer.Clip)) Samples.Add(Layer.Clip,Wave);
        }
}

bool UTTDSound::HasGameplayVoice() const
{
    return Voices.ContainsByPredicate([](const auto& V){ return V.IsValid() && V->IsPlaying(); });
}

void UTTDSound::Play(FName Cue, bool bUI, double Interval)
{
    const auto* Layers = TTDAudio::Bank().Find(Cue);
    if (!Layers || !GetWorld()->AllowAudioPlayback()) return;
    double& Last = LastPlay.FindOrAdd(Cue,-100.);
    const double Now = FPlatformTime::Seconds();
    if (Now - Last < Interval) return;
    Last = Now;
    if (!EffectsBus) EffectsBus = TTDAudio::Bus();
    Voices.RemoveAll([](const auto& V){ return !V.IsValid() || !V->IsPlaying(); });
    if (!bUI)
        if (auto* Ride = GetWorld()->GetSubsystem<UTTDRideFX>()) Ride->YieldAudio();
    for (const auto& Layer : *Layers)
    {
        auto& Clip = Samples.FindOrAdd(Layer.Clip);
        if (!Clip) Clip = TTDAudio::Load(Layer.Clip);
        auto* Audio = TTDAudio::Start(GetWorld(),Clip,EffectsBus,Layer.Volume,Layer.Pitch,bUI);
        if (!bUI && Audio) Voices.Add(Audio);
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("TTDSoundTest")))
            UE_LOG(LogTemp,Display,TEXT("TTDSound %s clip=%s playing=%d ui=%d"),
                *Cue.ToString(),*Layer.Clip.ToString(),Audio && Audio->IsPlaying(),bUI);
#endif
    }
}

void UTTDSound::BeginEffect(FName Id)
{
    Current = Id;
    if (!Id.IsNone()) Play(Id);
}

void UTTDSound::EndEffect(bool bNotify)
{
    for (auto Voice : Voices)
        if (auto* Audio = Voice.Get(); Audio && Audio->IsPlaying()) Audio->FadeOut(.09f,0.f);
    Voices.Reset();
    if (bNotify && !Current.IsNone()) Play(TEXT("Close"));
    Current = NAME_None;
    Previous = -1;
    PreviousSince = -1.f;
    bDanger = false;
}

void UTTDSound::React(int32 Stage, float Since, float Remaining)
{
    const FName Cue = TTDAudio::Reaction(Current, Previous, Stage);
    if (Cue == TEXT("Bounce"))
    {
        static const FName Bounce[] = { TEXT("Bounce"), TEXT("BounceB"), TEXT("BounceC") };
        RubberIndex = (RubberIndex+1) % UE_ARRAY_COUNT(Bounce);
        Play(Bounce[RubberIndex],false,.24);
    }
    else if (!Cue.IsNone()) Play(Cue,false,.18);
    else if (Current == TEXT("E02") && Stage == 1 && Previous == 1 && Since != PreviousSince)
        Play(TEXT("Splash"),false,.55);
    if (Current == TEXT("E04") && Stage != 4)
    {
        if (!bDanger && Remaining < .2f) Play(TEXT("Warning"),false,1.8);
        bDanger = Remaining < (bDanger ? .3f : .2f);
    }
    Previous = Stage;
    PreviousSince = Since;
}

void UTTDSound::Impact()
{
    if (Current == TEXT("Z09")) Play(TEXT("Impact"),false,.23);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDFeedbackTest, "TTD.Chaos.Audio",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTTDFeedbackTest::RunTest(const FString& Parameters)
{
    using namespace TTDAudio;
    TestNotNull(TEXT("Effects volume"), Bus());
    for (FName Id : {FName(TEXT("T01")),FName(TEXT("T02")),FName(TEXT("T04")),FName(TEXT("T05")),FName(TEXT("T06")),FName(TEXT("T07")),FName(TEXT("T08")),FName(TEXT("T09")),FName(TEXT("T10")),FName(TEXT("T11")),FName(TEXT("T12")),FName(TEXT("Z01")),FName(TEXT("Z02")),FName(TEXT("Z03")),FName(TEXT("Z04")),FName(TEXT("Z06")),FName(TEXT("Z07")),FName(TEXT("Z08")),FName(TEXT("Z09")),FName(TEXT("E01")),FName(TEXT("E02")),FName(TEXT("E03")),FName(TEXT("E04"))})
        TestTrue(Id.ToString(), Bank().Contains(Id));
    for (const auto& Pair : Bank())
    {
        TestTrue(Pair.Key.ToString(), !Pair.Value.IsEmpty());
        for (const auto& Layer : Pair.Value)
        {
            auto* Wave = Load(Layer.Clip);
            TestTrue(Layer.Clip.ToString(), Wave && Wave->GetDuration() > 0.f && Wave->GetDuration() < 10.f
                && Layer.Volume > 0 && Layer.Pitch > 0);
        }
    }
    TestEqual(TEXT("E01 0->1"), Reaction(TEXT("E01"),0,1), FName(TEXT("Lift")));
    TestEqual(TEXT("E02 0->1"), Reaction(TEXT("E02"),0,1), FName(TEXT("Splash")));
    TestEqual(TEXT("E03 0->1"), Reaction(TEXT("E03"),0,1), FName(TEXT("Bounce")));
    TestEqual(TEXT("E03 1->2"), Reaction(TEXT("E03"),1,2), FName(TEXT("Burst")));
    TestEqual(TEXT("E03 2->0"), Reaction(TEXT("E03"),2,0), FName(TEXT("Inflate")));
    TestEqual(TEXT("E04 0->4"), Reaction(TEXT("E04"),0,4), FName(TEXT("Fail")));
    TestEqual(TEXT("E01 1->1"), Reaction(TEXT("E01"),1,1), FName(TEXT("None")));
    TestEqual(TEXT("E03 0->0"), Reaction(TEXT("E03"),0,0), FName(TEXT("None")));
    return true;
}
#endif
