#include "RoadSpawnerManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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
    Poles->SetCollisionProfileName(TEXT("BlockAll"));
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
    if (Night==0)
    {
        for (auto& Light:Lights) Light->SetVisibility(false);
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
            Light->SetInnerConeAngle(24);
            Light->SetOuterConeAngle(52);
            Light->SetAttenuationRadius(1550);
            Light->RegisterComponent();
            Lights.Add(Light);
            Weights.Add(0);
            Assigned.Add(-1);
        }
        for(int& I:Assigned)
        {
            if (I<0) continue;
            if(Wanted.RemoveSingle(I)==0) I=-1;
        }
        for(int J=0;J<Lights.Num() && Wanted.Num();++J)
        {
            if(Assigned[J]>=0 || Weights[J]>0) continue;
            Assigned[J]=Wanted.Pop();
            Lights[J]->SetWorldLocationAndRotation(Heads[Assigned[J]],Aim[Assigned[J]]);
            Lights[J]->SetTemperature(LightTemperature);
        }
    }
    for(int I=0;I<Lights.Num();++I)
    {
        Weights[I]=FMath::FInterpConstantTo(Weights[I],Assigned[I]<0?0.f:1.f,Delta,3.f);
        Lights[I]->SetIntensity(LightIntensity*Night*Weights[I]);
        Lights[I]->SetVisibility(Weights[I]>0);
    }
}
