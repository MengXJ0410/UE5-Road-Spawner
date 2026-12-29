#include "RoadSpawnerPath.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Interfaces/IPluginManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "MeshDescriptionBuilder.h"
#include "StaticMeshAttributes.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"

namespace RoadBake
{
static const FName OutputTag(TEXT("RoadSpawner.Baked.v1"));

static void Error(const FString& Reason)
{
    UE_LOG(LogTemp, Error, TEXT("[RoadSpawner] %s"), *Reason);
    if (!FApp::IsUnattended())
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Reason));
}

static FString AssetName(const FString& Base)
{
    FString Path, Name;
    FAssetToolsModule::GetModule().Get().CreateUniqueAssetName(
        TEXT("/Game/RoadSpawner/")+Base, TEXT(""), Path, Name);
    return Path;
}

template<class T>
T* NewAsset(const FString& Path)
{
    auto* Asset = NewObject<T>(CreatePackage(*Path), *FPackageName::GetShortName(Path),
        RF_Public | RF_Standalone | RF_Transactional);
    FAssetRegistryModule::AssetCreated(Asset);
    Asset->MarkPackageDirty();
    return Asset;
}

static UMaterialInterface* Material(const FString& Name, FLinearColor Color)
{
    FString Path = TEXT("/Game/RoadSpawner/M_")+Name;
    if (UMaterialInterface* Existing = LoadObject<UMaterialInterface>(nullptr,
        *(Path+TEXT(".M_")+Name), nullptr, LOAD_NoWarn))
        return Existing;
    auto* M = NewAsset<UMaterial>(AssetName(TEXT("M_")+Name));
    auto* Tint = NewObject<UMaterialExpressionConstant3Vector>(M);
    Tint->Constant = Color;
    Tint->MaterialExpressionEditorX = -300;
    M->GetExpressionCollection().AddExpression(Tint);
    M->GetEditorOnlyData()->BaseColor.Connect(0,Tint);
    M->GetEditorOnlyData()->Roughness.UseConstant = true;
    M->GetEditorOnlyData()->Roughness.Constant = .84f;
    M->PostEditChange();
    return M;
}

static UStaticMesh* MakeMesh(const TArray<FVector3f>& Points, const FString& Name,
    FLinearColor Color, bool Solid)
{
    auto* Mesh = NewAsset<UStaticMesh>(AssetName(TEXT("SM_")+Name));
    Mesh->InitResources();
    Mesh->SetLightingGuid();
    auto& Settings = Mesh->AddSourceModel().BuildSettings;
    Settings.bRecomputeNormals = true;
    Settings.bRecomputeTangents = true;
    Settings.bUseFullPrecisionUVs = true;
    Settings.bGenerateLightmapUVs = false;
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material(Name,Color), *Name,*Name));
    auto* Desc = Mesh->CreateMeshDescription(0);
    FStaticMeshAttributes(*Desc).Register();
    FMeshDescriptionBuilder Builder;
    Builder.SetMeshDescription(Desc);
    Builder.SetNumUVLayers(1);
    auto Group = Builder.AppendPolygonGroup(*Name);
    for (int32 I=0; I<Points.Num(); I+=3)
    {
        FVertexInstanceID V[3];
        for (int32 J=0; J<3; J++)
        {
            const FVector P(Points[I+J]);
            V[J] = Builder.AppendInstance(Builder.AppendVertex(P));
            Builder.SetInstanceUV(V[J], FVector2D(P.X,P.Y)/400.);
        }
        Builder.AppendTriangle(V[0],V[1],V[2],Group);
    }
    Mesh->CommitMeshDescription(0);
    Mesh->CreateBodySetup();
    Mesh->GetBodySetup()->CollisionTraceFlag = Solid ? CTF_UseComplexAsSimple : CTF_UseSimpleAsComplex;
    Mesh->GetBodySetup()->bDoubleSidedGeometry = Solid;
    Mesh->Build(false);
    Mesh->PostEditChange();
    return Mesh;
}

static void Bake(UWorld* World)
{
    if (!World || World->WorldType!=EWorldType::Editor || GEditor->PlayWorld)
        return Error(TEXT("Open an editor level and stop play before baking."));
    if (World->IsPartitionedWorld())
        return Error(TEXT("This beta supports non-partitioned levels only."));
    ULevel* Level = World->GetCurrentLevel();
    TArray<AActor*> Old;
    FVector Origin = FVector::ZeroVector;
    TArray<FLampRoute> Routes;
    ARoadSpawnerManager* Manager=nullptr;
    FString CSV;
    for (AActor* Actor : Level->Actors)
    {
        if (!IsValid(Actor)) continue;
        if (Actor->IsA<AStaticMeshActor>() && Actor->ActorHasTag(OutputTag)) Old.Add(Actor);
        if (auto* Existing=Cast<ARoadSpawnerManager>(Actor)) Manager=Existing;
        auto* Guide = Cast<ARoadSpawnerPath>(Actor);
        if (!Guide) continue;
        auto& Route=Routes.AddDefaulted_GetRef();
        Route.RoadName=Guide->GetActorLabel();
        Route.Lanes=int32(Guide->Lanes);
        Route.Options=Guide->StreetLights;
        Route.GuardrailSide=Guide->GuardrailSide;
        auto* S = Guide->Path.Get();
        double Length = S->GetSplineLength();
        if (!FMath::IsFinite(Length) || Length<500 || Length>5000000)
            return Error(TEXT("Use splines between 5 m and 50 km."));
        int32 Steps = FMath::Max(2,FMath::CeilToInt(Length/150.));
        if (CSV.IsEmpty()) Origin = S->GetLocationAtDistanceAlongSpline(0,ESplineCoordinateSpace::World);
        CSV += FString::Printf(TEXT("%d\n"),int32(Guide->Lanes));
        for (int32 I=0; I<=Steps; I++)
        {
            const double Station = I==Steps && S->IsClosedLoop() ? 0. : Length*I/Steps;
            FVector P = (S->GetLocationAtDistanceAlongSpline(Station,ESplineCoordinateSpace::World)-Origin)*.01;
            Route.Points.Add(Origin+P*100.);
            CSV+=FString::Printf(TEXT("%.5f,%.5f,%.5f\n"),P.X,P.Y,P.Z);
        }
    }
    if (CSV.IsEmpty()) return Error(TEXT("Add a Road Spawner Path to the current level first."));
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("RoadSpawner")/FGuid::NewGuid().ToString());
    if (!IFileManager::Get().MakeDirectory(*Dir,true) ||
        !FFileHelper::SaveStringToFile(CSV,*(Dir/TEXT("paths.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        return Error(TEXT("Could not write Saved/RoadSpawner."));
    auto Plugin = IPluginManager::Get().FindPlugin(TEXT("RoadSpawner"));
    FString Script = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir()/TEXT("Resources/Python/bake.py"));
    FString Python = FPlatformMisc::GetEnvironmentVariable(TEXT("ROADSPAWNER_PYTHON"));
    if (Python.IsEmpty()) Python=TEXT("python");
    FString Out,Err;
    int32 Exit=-1;
    FScopedSlowTask Wait(1,FText::FromString(TEXT("Building road junctions and paint...")));
    Wait.MakeDialog();
    bool Started=FPlatformProcess::ExecProcess(*Python,*FString::Printf(TEXT("-E -s \"%s\" \"%s\""),*Script,*Dir),&Exit,&Out,&Err);
    if (!Started || Exit)
        return Error(TEXT("Check ROADSPAWNER_PYTHON and requirements.txt.\n")+Err.Right(1600));
    UE_LOG(LogTemp,Display,TEXT("[RoadSpawner] %s"),*Out);
    const FString Names[]={TEXT("Asphalt"),TEXT("White"),TEXT("Yellow")};
    const FLinearColor Colors[]={{.075f,.08f,.09f},{.87f,.86f,.78f},{1.f,.58f,.035f}};
    TArray<FVector3f> Parts[3];
    for (int32 I=0; I<3; I++)
    {
        TArray<uint8> Data;
        if (!FFileHelper::LoadFileToArray(Data,*(Dir/(Names[I]+TEXT(".bin")))) ||
            Data.Num()%(3*sizeof(FVector3f)) || (I==0 && !Data.Num()))
            return Error(TEXT("Incomplete road mesh output."));
        if (!Data.Num()) continue;
        Parts[I].SetNumUninitialized(Data.Num()/sizeof(FVector3f));
        FMemory::Memcpy(Parts[I].GetData(),Data.GetData(),Data.Num());
        for (auto& P : Parts[I]) if (P.ContainsNaN()) return Error(TEXT("Invalid mesh vertex."));
    }
    TArray<uint8> WalkData;
    if (!FFileHelper::LoadFileToArray(WalkData,*(Dir/TEXT("walks.bin"))) || WalkData.Num()%(2*sizeof(FVector3f)))
        return Error(TEXT("Missing crosswalk clearances."));
    TArray<FVector> Walks;
    for (int I=0;I<WalkData.Num();I+=sizeof(FVector3f))
    {
        FVector3f V;
        FMemory::Memcpy(&V,WalkData.GetData()+I,sizeof(V));
        if (V.ContainsNaN() || V.Z<=0) return Error(TEXT("Invalid crosswalk clearance."));
        Walks.Emplace(Origin.X+V.X,Origin.Y+V.Y,V.Z);
    }
    FScopedTransaction Undo(FText::FromString(TEXT("Bake Road Spawner network")));
    Level->Modify();
    TArray<AActor*> Added;
    for (int32 I=0; I<3; I++)
    {
        if (Parts[I].IsEmpty()) continue;
        auto* Mesh=MakeMesh(Parts[I],Names[I],Colors[I],I==0);
        FActorSpawnParameters Params;
        Params.OverrideLevel=Level;
        Params.ObjectFlags |= RF_Transactional;
        auto* Actor=World->SpawnActor<AStaticMeshActor>(Origin,FRotator::ZeroRotator,Params);
        if (!Actor || !Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh))
        {
            if (Actor) World->EditorDestroyActor(Actor,true);
            for (auto* A:Added) World->EditorDestroyActor(A,true);
            return Error(TEXT("Failed to place meshes. Previous output was retained."));
        }
        Added.Add(Actor);
        Actor->Tags.Add(OutputTag);
        Actor->SetActorLabel(TEXT("Road Spawner ")+Names[I]);
        auto* C=Actor->GetStaticMeshComponent();
        C->SetCastShadow(I==0);
        C->SetCollisionProfileName(I==0 ? TEXT("BlockAll") : TEXT("NoCollision"));
    }
    for (auto* A:Old) World->EditorDestroyActor(A,true);
    if (!Manager)
    {
        FActorSpawnParameters Spawn;
        Spawn.OverrideLevel=Level;
        Manager=World->SpawnActor<ARoadSpawnerManager>(Spawn);
    }
    if (Manager)
    {
        Manager->Modify();
        Manager->BakedWalks=MoveTemp(Walks);
        Manager->BakedRoutes=MoveTemp(Routes);
        Manager->RebuildStreetLights();
        Manager->RebuildGuardrails();
    }
    World->MarkPackageDirty();
    GEditor->RedrawLevelEditingViewports();
    UE_LOG(LogTemp,Display,TEXT("[RoadSpawner] Baked %d mesh actors."),Added.Num());
}
}

ARoadSpawnerPath::ARoadSpawnerPath()
{
    bIsEditorOnlyActor=true;
    Path=CreateDefaultSubobject<USplineComponent>(TEXT("RoadPath"));
    SetRootComponent(Path);
    Path->SetLocationAtSplinePoint(1,FVector(16000,0,0),ESplineCoordinateSpace::Local);
    Path->SetClosedLoop(false);
}

void ARoadSpawnerPath::BakeCurrentLevel() { RoadBake::Bake(GetWorld()); }

class FRoadSpawnerModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        if (!IsRunningCommandlet())
            UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FRoadSpawnerModule::RegisterMenus));
    }
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        auto& Section = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("RoadSpawner");
        Section.AddMenuEntry("BakeRoads",FText::FromString(TEXT("Bake Road Spawner Network")),
            FText::FromString(TEXT("Replace generated actors in the current level.")),FSlateIcon(),
            FUIAction(FExecuteAction::CreateLambda([]{ RoadBake::Bake(GEditor->GetEditorWorldContext().World()); })));
    }
    virtual void ShutdownModule() override
    {
        if (UObjectInitialized() && !IsRunningCommandlet())
        {
            UToolMenus::UnRegisterStartupCallback(this);
            UToolMenus::UnregisterOwner(this);
        }
    }
};
IMPLEMENT_MODULE(FRoadSpawnerModule, RoadSpawner)
