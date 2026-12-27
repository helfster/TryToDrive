#include "UnrealClient.h"
#include "Misc/AutomationTest.h"
#include "UObject/StructOnScope.h"

// Isolated display fixture. It runs only with the explicit editor command-line switch.
// Input and contact tests use the ordinary gameplay path without this switch.
void UTTDRideFX::Demo(float Dt)
{
    static const bool bDemo=FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXShow"));
    static const bool bLive=FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXLive"));
    if ((!bDemo && !bLive) || !Bike->HasAuthority()) return;
    if (!Ride::Field<FBoolProperty>(Bike.Get(),"bIsLoadingFinished") && Clock<18.f) return;
    if (bLive)
    {
        // Exercise the real trampoline graph, wheel contacts and landing gate, not the presentation fixture.
        DemoTime+=Dt;
        if (DemoStep==0 && DemoTime>2.f)
        {
            ++DemoStep;
            for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            {
                if (It->GetClass()->GetFName()!="level_trampoline_C") continue;
                UFunction* Fn=It->FindFunction(TEXT("Launch Player"));
                UE_LOG(LogTemp,Display,TEXT("RideFX live pad %s parms=%d"),*GetNameSafe(Fn),Fn ? int32(Fn->NumParms) : -1);
                if (!Fn || Fn->NumParms!=1) continue;
                FObjectProperty* Prop=FindFProperty<FObjectProperty>(Fn,TEXT("Bike Ref"));
                if (!Prop) continue;
                FStructOnScope Args(Fn);
                Prop->SetObjectPropertyValue_InContainer(Args.GetStructMemory(),Bike.Get());
                It->ProcessEvent(Fn,Args.GetStructMemory());
                UE_LOG(LogTemp,Display,TEXT("RideFX live trampoline %s"),*It->GetName());
                break;
            }
        }
        if (DemoStep==1 && DemoTime>6.f)
        {
            ++DemoStep;
            if (auto* Body=Cast<UPrimitiveComponent>(Bike->GetRootComponent()))
                Body->SetPhysicsLinearVelocity(FVector(0,0,420));
            UE_LOG(LogTemp,Display,TEXT("RideFX live lift"));
        }
        if (DemoStep==2 && DemoTime>9.f)
        {
            ++DemoStep;
            UE_LOG(LogTemp,Display,TEXT("RideFX live done air=%.3f ground=%.3f"),Air,Ground);
        }
        return;
    }
    static const FName Steps[]={"Slip","Land","Snow","Ice","Candy","Ready","Jump","Head","Body","Rush",
        "Check","Pad","Near","Ask","Swap","Double","Together","Frame","Finish"};
    if (DemoStep>=UE_ARRAY_COUNT(Steps)) return;
    DemoTime+=Dt;
#if TT_ENABLE_PRACTICE
    if (!DemoStep && !bSnap && DemoTime>.6f && DemoTime-Dt<=.6f)
        for (TActorIterator<ATTDChaosManager> It(GetWorld()); It; ++It)
            It->DebugEffect(FParse::Param(FCommandLine::Get(),TEXT("TTDRideFXChaos")) ? TEXT("Z09") : TEXT("Stop"));
#endif
    const FName Id=Steps[DemoStep];
    if (bSnap)
    {
        if (Id=="Check" && DemoTime>=.06f && DemoTime-Dt<.06f && GetWorld()->GetNetMode()==NM_Standalone)
            Burst("Near",Bike->GetActorLocation()+FVector(90,20,110),1.f);
        if (DemoTime < (Id=="Finish" ? .43f : .092f) || FScreenshotRequest::IsScreenshotRequested()) return;
        int32 Count=0;
        for (auto& B : Bits) if (B.Mesh.IsValid() && B.Mesh->IsVisible()) ++Count;
        UE_LOG(LogTemp,Display,TEXT("RideFX frame %s visible=%d pool=%d"),*Id.ToString(),Count,Bits.Num());
        if (GetWorld()->GetNetMode()==NM_Standalone && !FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
        {
            const FString File=FString::Printf(TEXT("RideFX26/%u-%02d-%s.png"),FPlatformProcess::GetCurrentProcessId(),DemoStep,*Id.ToString());
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),File),true,false,false,FIntRect(),true);
        }
        bSnap=false;
        ++DemoStep;
        DemoTime=0;
        if (DemoStep==UE_ARRAY_COUNT(Steps)) UE_LOG(LogTemp,Display,TEXT("RideFX sequence complete"));
        return;
    }
    if (DemoTime<(DemoStep ? .91f : 4.5f)) return;
    if (!bSnap)
    {
        const FVector P=Bike->GetActorLocation();
        const FVector F=Bike->GetActorForwardVector();
        const FVector R=Bike->GetActorRightVector();
        const auto& W=Move->GetWheelState(1);
        const FVector Tire=W.bInContact ? W.ContactPoint : P-F*70;
        if (Id=="Double" || Id=="Together")
        {
            Emit("Land",Tire,.84f);
            Emit("Land",Tire+F*150,.88f);
            if (Id=="Together") { Emit("Jump",P); Emit("Check",P); }
        }
        else if (Id=="Ready" || Id=="Jump")
        {
            const FName Key=Id=="Ready" ? TEXT("OnCoopJumpPrepare") : TEXT("OnCoopJump");
            auto* Event=FindFProperty<FMulticastDelegateProperty>(Bike->GetClass(),Key);
            if (Event && Event->SignatureFunction && Event->SignatureFunction->NumParms==0)
            {
                const auto* Dispatch=Event->GetMulticastDelegate(Event->ContainerPtrToValuePtr<void>(Bike.Get()));
                if (Dispatch) Dispatch->ProcessDelegate<UObject>(nullptr);
            }
        }
        else if (Id=="Head" || Id=="Body")
        {
            FVector Q=P+FVector(0,0,Id=="Head" ? 160 : 90);
            for (auto* C : Bike->GetComponents())
                if (auto* Mesh=Cast<USkeletalMeshComponent>(C); Mesh && Mesh->GetFName()=="stylized_man_rear")
                    Q=Mesh->GetSocketLocation(Id=="Head" ? TEXT("HeadTop_End") : TEXT("Spine1"));
            Emit(Id,Q);
        }
        else if (Id=="Rush") Emit(Id,P+FVector(0,0,96));
        else if (Id=="Frame") Emit(Id,P+R*35.+FVector(0,0,45));
        else if (Id=="Near") Emit(Id,P+R*138.+FVector(0,0,135));
        else Emit(Id,Ride::IsLand(Id)||Ride::IsSlip(Id) ? Tire : P,.9f);
        bSnap=true;
        DemoTime=0;
        return;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDRideOrderTest,"TTD.RideFX.Mix",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTTDRideOrderTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Checkpoint wins over landing"),Ride::Priority("Check")>Ride::Priority("Land"));
    TestTrue(TEXT("Jump wins over slip"),Ride::Priority("Jump")>Ride::Priority("Slip"));
    TestTrue(TEXT("Finish wins over checkpoint"),Ride::Priority("Finish")>Ride::Priority("Check"));
    TestTrue(TEXT("Protect bell attack"),Ride::HoldVoice(7,4,.4f));
    TestFalse(TEXT("Delayed completion cannot swallow a frame hit"),Ride::HoldVoice(7,4,-.3f));
    TestFalse(TEXT("Pad replaces old bell"),Ride::HoldVoice(7,5,-.35f));
    TestFalse(TEXT("Finish can take over immediately"),Ride::HoldVoice(7,8,.6f));
    TestFalse(TEXT("Double contact"),Ride::Accept(3,3,0,0));
    TestTrue(TEXT("Confirmed jump follows ready"),Ride::Accept(6,0,5,.31f));
    TestFalse(TEXT("Road grit cannot cover stars"),Ride::Accept(2,0,4,.09f));
    TestFalse(TEXT("Nearby flyby cannot erase checkpoint"),Ride::Accept(4,0,7,.28f));
    TestTrue(TEXT("Landing after protected period"),Ride::Accept(3,0,5,.08f));
    TestTrue(TEXT("All surfaces are in the same landing group"),Ride::IsLand("Land")&&Ride::IsLand("Candy")&&Ride::IsLand("Ice")&&Ride::IsLand("Snow"));
    return true;
}
