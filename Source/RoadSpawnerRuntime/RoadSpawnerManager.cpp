#include "RoadSpawnerManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Level.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "UObject/ConstructorHelpers.h"
#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif
IMPLEMENT_MODULE(FDefaultModuleImpl, RoadSpawnerRuntime)

static FIntPoint Cell(FVector P)
{
    return {FMath::FloorToInt32(P.X/10000), FMath::FloorToInt32(P.Y/10000)};
}

void ARoadSpawnerManager::PostLoad()
{
    Super::PostLoad();
    if(GuardrailInset_DEPRECATED>=0.f)
    {
        TwoLaneGuardrailInset=FourLaneGuardrailInset=FMath::Clamp(GuardrailInset_DEPRECATED*100.f,-150.f,250.f);
        GuardrailInset_DEPRECATED=-1.f;
    }
}

ARoadSpawnerManager::ARoadSpawnerManager()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    RootComponent->SetMobility(EComponentMobility::Static);
    Poles=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Poles"));
    Poles->SetupAttachment(RootComponent);
    Poles->SetMobility(EComponentMobility::Static);
    Poles->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Lamp(TEXT("/RoadSpawner/SM_StreetLight_B"));
    StreetLightMesh=Lamp.Object;
    auto RailBatch=[this](FName Name,UStaticMesh* Mesh,bool Blocking)
    {
        auto* Batch=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Name);
        Batch->SetupAttachment(RootComponent);
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetStaticMesh(Mesh);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCollisionProfileName(Blocking?TEXT("BlockAll"):TEXT("NoCollision"));
        return Batch;
    };
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/RoadSpawner/SM_RailTube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Wave(TEXT("/RoadSpawner/SM_RailWave"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> TubePost(TEXT("/RoadSpawner/SM_TubePost"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> WavePost(TEXT("/RoadSpawner/SM_WavePost"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Terminal(TEXT("/RoadSpawner/SM_WaveTerminal"));
#if WITH_EDITORONLY_DATA
    static ConstructorHelpers::FObjectFinder<UStaticMesh> TallTube(TEXT("/RoadSpawner/SM_RailTubeFour"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> TallPost(TEXT("/RoadSpawner/SM_TubePostFour"));
    ThreeRails=Tube.Object;
    ThreePost=TubePost.Object;
    FourRails=TallTube.Object;
    FourPost=TallPost.Object;
#endif
    WaveTerminals=RailBatch(TEXT("WaveTerminals"),Terminal.Object,false);
    TubeRails=RailBatch(TEXT("TubeRails"),Tube.Object,true);
    WaveRails=RailBatch(TEXT("WaveRails"),Wave.Object,true);
    TubePosts=RailBatch(TEXT("TubePosts"),TubePost.Object,false);
    WavePosts=RailBatch(TEXT("WavePosts"),WavePost.Object,false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Patch(TEXT("/RoadSpawner/M_RoadFalloff"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Halo(TEXT("/RoadSpawner/M_LampDistant"));
    Quad=Plane.Object;
    GroundMaterial=Patch.Object;
    HaloMaterial=Halo.Object;
    Poles->SetCollisionProfileName(TEXT("BlockAll"));
}

// Two shared batches. Instance index matches Poles for the ground masks.
void ARoadSpawnerManager::BuildDistantLighting()
{
    auto MakeBatch=[&](UMaterialInterface* Mat,int Floats)
    {
        auto* Batch=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
        Batch->SetStaticMesh(Quad);
        Batch->SetMaterial(0,Mat);
        Batch->SetNumCustomDataFloats(Floats);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCastShadow(false);
        Batch->SetVisibleInRayTracing(false);
        Batch->SetVisibility(false);
        Batch->RegisterComponent();
        return Batch;
    };
    if(!Ground) Ground=MakeBatch(GroundMaterial,1);
    if(!Halos) Halos=MakeBatch(HaloMaterial,0);
    Ground->ClearInstances();
    Halos->ClearInstances();
    TArray<UStaticMeshComponent*> Roads;
    for(AActor* Actor:GetLevel()->Actors)
        if(IsValid(Actor) && (Actor->ActorHasTag(TEXT("RoadSpawner.ExternalDeck")) || Actor->ActorHasTag(TEXT("RoadSpawner.Baked.v1"))))
            if(auto* Deck=Cast<AStaticMeshActor>(Actor))
                if(Deck->GetStaticMeshComponent()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
                    Roads.Add(Deck->GetStaticMeshComponent());
    TArray<FTransform> Spots,Glints;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(StreetLightSurface),true);
    int Hits=0;
    for(int I=0;I<Heads.Num();++I)
    {
        FTransform T;
        Poles->GetInstanceTransform(I,T,true);
        double K=T.GetScale3D().X;
        FVector In=T.GetUnitAxis(EAxis::X);
        FVector P=T.GetLocation()+In*(365*K);
        FVector Up=FVector::UpVector;
        for(auto* Deck:Roads)
        {
            FHitResult Hit;
            if(Deck->LineTraceComponent(Hit,P+FVector(0,0,200),P-FVector(0,0,200),Params))
            {
                P=Hit.ImpactPoint;
                Up=Hit.ImpactNormal;
                ++Hits;
                break;
            }
        }
        Spots.Emplace(FRotationMatrix::MakeFromZX(Up,In).ToQuat(),P+Up*5.,FVector(GroundLightWidth*K,GroundLightLength*K,1));
        for(int J=0;J<3;++J)
            Glints.Emplace(FRotator(J==0?0:90,J==2?90:0,0),Heads[I]+FVector(0,0,9*K),FVector(1.8*K));
    }
    Ground->SetCustomPrimitiveDataFloat(1,1.f+2.f*FMath::Clamp(GroundLightSoftness,0.f,1.f));
    Ground->AddInstances(Spots,false,true,false);
    Halos->AddInstances(Glints,false,true,false);
    UE_LOG(LogTemp,Display,TEXT("RoadSpawner distant patches %d, road hits %d, glint quads %d"),Spots.Num(),Hits,Glints.Num());
}

void ARoadSpawnerManager::InitLighting()
{
    Grid.Reset();
    Heads.Reset();
    Aim.Reset();
    for (int32 I=0; I<Poles->GetInstanceCount(); ++I)
    {
        FTransform T;
        Poles->GetInstanceTransform(I,T,true);
        const FVector P=T.TransformPosition(FVector(186,0,718));
        Aim.Add(FRotator(-77,T.Rotator().Yaw,0));
        Grid.FindOrAdd(Cell(P)).Add(Heads.Add(P));
    }
    BuildDistantLighting();
    CheckTime=SortTime=0;
    ApplyNight(0);
}
void ARoadSpawnerManager::BeginPlay()
{
    Super::BeginPlay();
    Preview=false;
    InitLighting();
    if (!bEnableStreetLights || !Heads.Num()) SetActorTickEnabled(false);
}
void ARoadSpawnerManager::SetAmbientBrightness(float Value)
{
    Ambient=Value; // negative restores scene sampling
    CheckTime=0;
}
void ARoadSpawnerManager::ApplyNight(float Factor)
{
    Night=Factor;
    Poles->SetCustomPrimitiveDataFloat(0,Night);
    if(Ground && Halos)
    {
        const float Power=Night*LightIntensity/24.f;
        Ground->SetCustomPrimitiveDataFloat(0,Power*DistantGroundStrength);
        Halos->SetCustomPrimitiveDataFloat(0,Power*DistantHaloStrength);
        Ground->SetVisibility(Power*DistantGroundStrength>0);
        Halos->SetVisibility(Power*DistantHaloStrength>0);
    }
    if (Night==0)
    {
        for (auto& Light:Lights) Light->SetVisibility(false);
        if(Ground) for(int I:Assigned) if(I>=0) Ground->SetCustomDataValue(I,0,0,true);
        Assigned.Init(-1,Lights.Num());
        Weights.Init(0,Lights.Num());
    }
}
void ARoadSpawnerManager::PreviewNight()
{
#if WITH_EDITOR
    if (!GetWorld()->IsGameWorld() && bEnableStreetLights)
    {
        InitLighting();
        Preview=true;
        ApplyNight(1);
        UpdatePool(1);
    }
#endif
}
void ARoadSpawnerManager::PreviewDay()
{
#if WITH_EDITOR
    if (!GetWorld()->IsGameWorld())
    {
        Preview=false;
        ApplyNight(0);
    }
#endif
}
void ARoadSpawnerManager::Tick(float Delta)
{
    Super::Tick(Delta);
    if (!GetWorld()->IsGameWorld())
    {
        if (Preview) UpdatePool(Delta);
        return;
    }
    CheckTime-=Delta;
    if (CheckTime<=0)
    {
        CheckTime=1;
        float LevelValue=Ambient;
        if (Ambient<0)
        {
            LevelValue=0;
            for (TObjectIterator<ULightComponentBase> It;It;++It)
            {
                if (It->GetWorld()!=GetWorld() || !It->IsRegistered() || !It->IsVisible() ||
                    (It->GetOwner() && It->GetOwner()->IsHidden())) continue;
                float L=It->Intensity*It->GetLightColor().GetLuminance();
                if (auto* Sun=Cast<UDirectionalLightComponent>(*It))
                    LevelValue+=L*FMath::Max(0.,-Sun->GetForwardVector().Z);
                else if (It->IsA<USkyLightComponent>()) LevelValue+=.1f*L;
            }
        }
        Dark=bEnableStreetLights && bAutomaticLighting && LevelValue<AmbientThreshold*(Dark?1.15f:1.f);
    }
    float Target=Dark?1.f:0.f;
    if (Target!=Night) ApplyNight(FadeDuration<=0?Target:FMath::FInterpConstantTo(Night,Target,Delta,1.f/FadeDuration));
    if (Night>0) UpdatePool(Delta);
}
int32 ARoadSpawnerManager::GetActiveLightCount() const
{
    int32 Count=0;
    for (auto& Light:Lights) if (Light->IsVisible()) ++Count;
    return Count;
}
void ARoadSpawnerManager::UpdatePool(float Delta)
{
    SortTime-=Delta;
    if (SortTime<=0)
    {
        SortTime=.25f;
        FVector Eye;
        if (auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0)) Eye=Camera->GetCameraLocation();
#if WITH_EDITOR
        else if (GCurrentLevelEditingViewportClient) Eye=GCurrentLevelEditingViewportClient->GetViewLocation();
#endif
        else return;
        const double Radius=FMath::Clamp(LightDistance,0.f,1000.f)*100.;
        const auto A=Cell(Eye-FVector(Radius)),B=Cell(Eye+FVector(Radius));
        TArray<int32> Wanted;
        for(int X=A.X;X<=B.X;++X)
            for(int Y=A.Y;Y<=B.Y;++Y)
                if (auto* List=Grid.Find({X,Y}))
                    for(int I:*List) if(FVector::DistSquared(Eye,Heads[I])<Radius*Radius) Wanted.Add(I);
        Wanted.Sort([&](int I,int J){return FVector::DistSquared(Eye,Heads[I])<FVector::DistSquared(Eye,Heads[J]);});
        Wanted.SetNum(FMath::Min(Wanted.Num(),FMath::Clamp(MaxActiveLights,0,128)));
        while (Lights.Num()<Wanted.Num())
        {
            auto* Light=NewObject<USpotLightComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetVisibility(false);
            Light->SetCastShadows(false);
            Light->SetIntensityUnits(ELightUnits::Lumens);
            Light->SetUseTemperature(true);
            Light->RegisterComponent();
            Lights.Add(Light);
            Weights.Add(0);
            Assigned.Add(-1);
            Targets.Add(0);
        }
        // Keep a retiring slot bound to its lamp until the complementary mask reaches full strength.
        auto Target=[&](int Index)
        {
            const double D=FVector::Distance(Eye,Heads[Index]);
            return float(1.-FMath::SmoothStep(.7*Radius,Radius,D));
        };
        for(int J=0;J<Assigned.Num();++J)
        {
            int I=Assigned[J];
            if(I>=0) Targets[J]=Wanted.RemoveSingle(I)?Target(I):0.f;
        }
        for(int J=0;J<Lights.Num() && Wanted.Num();++J)
        {
            if(Assigned[J]>=0) continue;
            Assigned[J]=Wanted.Pop();
            Targets[J]=Target(Assigned[J]);
            Lights[J]->SetWorldLocationAndRotation(Heads[Assigned[J]],Aim[Assigned[J]]);
            // Tall custom lamps still need to reach the pavement.
            FTransform Pole;
            Poles->GetInstanceTransform(Assigned[J],Pole,true);
            // Apply to recycled lights as well, including repeated editor previews.
            const float Outer=FMath::Clamp(OuterConeAngle,1.f,80.f);
            Lights[J]->SetInnerConeAngle(FMath::Clamp(InnerConeAngle,0.f,Outer-.1f));
            Lights[J]->SetOuterConeAngle(Outer);
            Lights[J]->SetAttenuationRadius(FMath::Max(100.*AttenuationRadius,1150.*Pole.GetScale3D().X));
            Lights[J]->SetTemperature(LightTemperature);
        }
    }
    bool Dirty=false;
    for(int I=0;I<Lights.Num();++I)
    {
        if(Assigned[I]<0) continue;
        const float Prev=Weights[I];
        Weights[I]=FMath::FInterpConstantTo(Prev,Targets[I],Delta,2.f);
        if(Weights[I]!=Prev)
        {
            Ground->SetCustomDataValue(Assigned[I],0,Weights[I],false);
            Dirty=true;
        }
        Lights[I]->SetIntensity(LightIntensity*Night*Weights[I]);
        Lights[I]->SetVisibility(Weights[I]>0);
        if(Weights[I]==0 && Targets[I]==0) Assigned[I]=-1;
    }
    if(Dirty) Ground->MarkRenderStateDirty();
}
