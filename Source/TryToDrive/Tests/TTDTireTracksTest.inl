// Editor-only physics run followed by an offscreen sheet of representative loaded surface materials.
void FTTDTrackRuntime::Inspect(UWorld& World, float Time)
{
    using namespace TTDTread;
    auto* PC = World.GetFirstPlayerController();
    auto* Body = Cast<UPrimitiveComponent>(Bike->GetRootComponent());
    if (!PC || !Body || !Move->IsPhysicsStateCreated() || Move->GetNumWheels()<2 || Time < 18.f) return;
    auto Shot = [&](const TCHAR* Name)
    {
        const auto File = FPaths::Combine(FPaths::ProjectSavedDir(),FString::Printf(TEXT("Tread-%u-%s.png"),FPlatformProcess::GetCurrentProcessId(),Name));
        FScreenshotRequest::RequestScreenshot(File,false,false,false,FIntRect(),true);
    };
    if (Stage == 0)
    {
        if (!Move->GetWheelState(0).bInContact && !Move->GetWheelState(1).bInContact && Time < 32.f) return;
#if TT_ENABLE_PRACTICE
        for (TActorIterator<ATTDChaosManager> It(&World); It; ++It) It->DebugEffect(TEXT("Stop"));
        Move->DriveSample = FVector(0.,.85,0.);
#endif
        TestTime = Time;
        ++Stage;
        return;
    }
    const float Age = Time-TestTime;
    if (Stage == 1 && Age > 1.4f)
    {
        UE_LOG(LogTemp,Display,TEXT("Tread drive map=%s speed=%.1f counts=%d/%d ground=%d/%d"),
            *World.GetMapName(),Move->GetForwardSpeed(),Samples[0],Samples[1],Move->GetWheelState(0).bInContact,Move->GetWheelState(1).bInContact);
        Shot(TEXT("Drive"));
        ++Stage;
    }
    if (Stage == 2 && Age > 1.85f)
    {
        Body->SetPhysicsLinearVelocity(FVector(0,0,410.f),true);
#if TT_ENABLE_PRACTICE
        Move->DriveSample = FVector(0,0,.91);
#endif
        ++Stage;
    }
    if (Stage == 3 && Age > 4.7f)
    {
        UE_LOG(LogTemp,Display,TEXT("Tread reverse speed=%.1f breaks=%d counts=%d/%d"),Move->GetForwardSpeed(),Breaks,Samples[0],Samples[1]);
#if TT_ENABLE_PRACTICE
        Move->DriveSample.Reset();
#endif
        Shot(TEXT("Return"));
        ++Stage;
    }
    if (Stage == 4 && Age > 5.f && FParse::Param(FCommandLine::Get(),TEXT("TTDTracksRamp")))
    {
        auto* A=World.SpawnActor<AActor>();
        auto* Deck=NewObject<UStaticMeshComponent>(A,NAME_None,RF_Transient);
        A->SetRootComponent(Deck);
        Deck->SetMobility(EComponentMobility::Movable);
        Deck->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Deck->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Deck->RegisterComponent();
        const FRotator Rot(-12,Bike->GetActorRotation().Yaw,0);
        const FVector Top=Bike->GetActorLocation()+FVector(0,0,1800);
        const FVector Normal=Rot.RotateVector(FVector::UpVector);
        Deck->SetWorldTransform(FTransform(Rot,Top-Normal*25.,FVector(35,12,.5)));
        Bike->SetActorLocationAndRotation(Top+Normal*82.-Rot.Vector()*800.,Rot,false,nullptr,ETeleportType::TeleportPhysics);
        Body->SetPhysicsLinearVelocity(Rot.Vector()*145.);
        Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
#if TT_ENABLE_PRACTICE
        Move->DriveSample=FVector(.16,.42,0.);
#endif
        Ramp=Deck;
        Stage=8;
        return;
    }
    if (Stage==8 && Age>6.4f && Ramp.IsValid())
    {
        for (auto& P:Pools)
        {
            if (P.Anchor.Get()!=Ramp.Get() || !P.Mesh.IsValid() || !P.Mesh->GetInstanceCount()) continue;
            FTransform Before,After;
            P.Mesh->GetInstanceTransform(0,Before,true);
            const FVector Travel(0,0,24);
            Ramp->AddWorldOffset(Travel);
            P.Mesh->GetInstanceTransform(0,After,true);
            UE_LOG(LogTemp,Display,TEXT("Tread ramp stamps=%d anchorError=%.3f alignment=%.3f"),OnRamp,
                FVector::Dist(Before.GetLocation()+Travel,After.GetLocation()),After.GetUnitAxis(EAxis::Z)|Ramp->GetUpVector());
        }
        Shot(TEXT("Ramp"));
        Stage=9;
    }
    if (Stage==9 && Age>6.7f)
    {
#if TT_ENABLE_PRACTICE
        Move->DriveSample.Reset();
#endif
        Stage=10;
    }
    if ((Stage==4 && Age>5.f) || Stage==10)
    {
        bShow = true;
        TMap<FString,UMaterialInterface*> SurfaceSet;
        TSet<UMaterialInterface*> All;
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            TInlineComponentArray<UStaticMeshComponent*> Components(*It);
            for (auto* C : Components)
            {
                if (!C || !C->IsVisible() || !C->IsCollisionEnabled() || !C->GetStaticMesh()) continue;
                for (int32 I=0; I<C->GetNumMaterials(); ++I)
                {
                    auto* Mat = C->GetMaterial(I);
                    if (!Mat || All.Contains(Mat) || Mat->GetBlendMode()!=BLEND_Opaque) continue;
                    All.Add(Mat);
                    const FString Key = Mat->GetName() + TEXT(" ") + C->GetStaticMesh()->GetName();
                    FString Category = Surface(Key).Name;
                    if (Category == TEXT("Solid"))
                        for (const TCHAR* Other : {TEXT("rock"),TEXT("concrete"),TEXT("road"),TEXT("stone"),TEXT("brick"),TEXT("plastic"),TEXT("asphalt"),TEXT("ground")})
                            if (Key.Contains(Other)) { Category=Other; break; }
                    if (!SurfaceSet.Contains(Category)) SurfaceSet.Add(Category,Mat);
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Tread materials total=%d families=%d"),All.Num(),SurfaceSet.Num());
        FVector Center = Bike->GetActorLocation()+FVector(0,0,2900);
        auto* Cam = World.SpawnActor<ACameraActor>(Center+FVector(0,0,435),FRotator(-90,-90,0));
        Camera = Cam;
        Cam->GetCameraComponent()->SetFieldOfView(85.f);
        PC->bAutoManageActiveCameraTarget = false;
        PC->SetViewTarget(Cam);
        auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* InkPool = Pool(World,nullptr);
        if (!InkPool || !Cube) { UE_LOG(LogTemp,Error,TEXT("Tread missing assets")); return; }
        TArray<FString> Names;
        SurfaceSet.GetKeys(Names);
        Names.Sort();
        for (int32 K=0; K<FMath::Min(12,Names.Num()); ++K)
        {
            const auto& Key = Names[K];
            const auto& Profile = Surface(Key==TEXT("Ice") ? TEXT("pm_ice") : Key);
            auto* Plane = NewObject<UStaticMeshComponent>(Cam,NAME_None,RF_Transient);
            Plane->SetStaticMesh(Cube);
            Plane->SetMaterial(0,SurfaceSet[Key]);
            Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Plane->SetCastShadow(false);
            Plane->RegisterComponent();
            const FVector Offset = Center+FVector((K%4-1.5)*196,(K/4-1)*146,0);
            Plane->SetWorldTransform(FTransform(FQuat::Identity,Offset-FVector(0,0,4),FVector(1.93,1.43,.08)));
            UE_LOG(LogTemp,Display,TEXT("Tread panel %d %s %s"),K,*Key,*SurfaceSet[Key]->GetName());
            for (int32 Lane=0; Lane<2; ++Lane)
                for (int32 N=0; N<15; ++N)
                {
                    FTransform T(FRotator::ZeroRotator,Offset+FVector((N-7)*12,Lane?16:-16,.45),FVector(.122,Profile.Width/100.,1.));
                    InkPool->Stamp(T,Time,Lane ? .55f : Profile.Opacity,FMath::Frac(N*12.f/Pitch),12.f/Pitch,Profile.Softness);
                }
        }
        TestTime = Time;
        Stage = 5;
        return;
    }
    if (Stage == 5 && Age > 1.1f)
    {
        if (Camera.IsValid()) PC->SetViewTarget(Camera.Get());
        Shot(TEXT("Surfaces"));
        ++Stage;
    }
    if (Stage == 6 && Age > 6.8f)
    {
        UE_LOG(LogTemp,Display,TEXT("Tread complete count=%d/%d breaks=%d poolsAfterFade=%d"),Samples[0],Samples[1],Breaks,Pools.Num());
        ++Stage;
        FPlatformMisc::RequestExit(false);
    }
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTTDTreadTest,"TTD.Tires.Contact",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTTDTreadTest::RunTest(const FString&)
{
    using namespace TTDTread;
    TestTrue(TEXT("forward"),Continuous(26,1,.05f));
    TestTrue(TEXT("reverse"),Continuous(FVector(-26,0,0).Size(),1,.05f));
    TestFalse(TEXT("reset"),Continuous(260,1,.05f));
    TestFalse(TEXT("ledge"),Continuous(28,.5f,.05f));
    TestFalse(TEXT("lost contact"),Continuous(10,1,.32f));
    TestTrue(TEXT("ice lighter than packed snow"),Surface(TEXT("pm_ice")).Opacity < Surface(TEXT("snow")).Opacity);
    TestTrue(TEXT("slip strength"),TTDTread::Ink(.2f,370,0) > TTDTread::Ink(.2f,0,0));
    TestTrue(TEXT("lateral skid"),TTDTread::Ink(.2f,0,370) > TTDTread::Ink(.2f,0,0));
    TestNotNull(TEXT("track material"),LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/content0/materials/TireTracks/M_TTD_Tread.M_TTD_Tread")));
    return true;
}
#endif
