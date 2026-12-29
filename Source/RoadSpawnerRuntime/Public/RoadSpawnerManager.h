#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoadSpawnerManager.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class USpotLightComponent;

USTRUCT(BlueprintType)
struct ROADSPAWNERRUNTIME_API FLampOptions
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Lights") bool bEnabled = true;
    UPROPERTY(EditAnywhere, Category="Lights") bool bFlipSingleSide = false;
    /** Zero uses the road class default. */
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ClampMin="0",Units="m")) float Spacing = 0;
    /** Zero uses the road class default. */
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ClampMin="0",ClampMax="3")) float Scale = 0;
};

USTRUCT(BlueprintType)
struct ROADSPAWNERRUNTIME_API FLampRoute
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Road") FString RoadName;
    UPROPERTY(EditAnywhere, Category="Road") int32 Lanes = 2;
    UPROPERTY(EditAnywhere, Category="Road") FLampOptions Options;
    UPROPERTY(EditAnywhere,AdvancedDisplay,Category="Road") TArray<FVector> Points;
};

UCLASS()
class ROADSPAWNERRUNTIME_API ARoadSpawnerManager : public AActor
{
    GENERATED_BODY()
public:
    ARoadSpawnerManager();
    UPROPERTY(EditAnywhere, Category="Street Lights") bool bEnableStreetLights = true;
    UPROPERTY(EditAnywhere, Category="Street Lights") TObjectPtr<UStaticMesh> StreetLightMesh;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m")) float SingleLaneSpacing=24;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m")) float TwoLaneSpacing=32;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m")) float FourLaneSpacing=40;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="0",Units="m")) float JunctionClearance=8;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="0",ClampMax="2",Units="m")) float RoadEdgeOffset=.45f;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="4.5",ClampMax="20",Units="m")) float CrosswalkSetback=5;
    UPROPERTY(EditAnywhere, Category="Lighting") bool bAutomaticLighting=true;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0")) float AmbientThreshold=.25f;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0")) float LightIntensity=24;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="1000",ClampMax="12000")) float LightTemperature=3500;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",Units="s")) float FadeDuration=3;
    UPROPERTY(EditAnywhere, Category="Performance",meta=(ClampMin="0",ClampMax="128")) int32 MaxActiveLights=32;
    UPROPERTY(EditAnywhere, Category="Performance",meta=(ClampMin="0",ClampMax="1000",Units="m")) float LightDistance=120;
    UPROPERTY(EditAnywhere, Category="Performance") bool bEnableDistanceLOD=true;
    UPROPERTY(VisibleAnywhere, Category="Output") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Poles;

#if WITH_EDITORONLY_DATA
    UPROPERTY(EditAnywhere,Category="Placement",meta=(TitleProperty="RoadName")) TArray<FLampRoute> ImportedRoutes;
    UPROPERTY() TArray<FLampRoute> BakedRoutes;
    // Endpoint pairs in XY centimetres. Z stores the exclusion radius.
    UPROPERTY() TArray<FVector> BakedWalks;
    UPROPERTY(EditAnywhere,AdvancedDisplay,Category="Placement") TArray<FVector> ImportedWalks;
#endif
    UFUNCTION(BlueprintCallable,Category="Lighting") void SetAmbientBrightness(float Value);
    UFUNCTION(BlueprintPure,Category="Lighting") float GetNightFactor() const { return Night; }
    UFUNCTION(BlueprintPure,Category="Lighting") int32 GetActiveLightCount() const;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights") void RebuildStreetLights();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights") void ClearStreetLights();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights") void PreviewNight();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights") void PreviewDay();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual bool ShouldTickIfViewportsOnly() const override { return Preview; }
private:
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<USpotLightComponent>> Lights;
    TArray<int32> Assigned;
    TArray<float> Weights;
    TMap<FIntPoint,TArray<int32>> Grid;
    TArray<FVector> Heads;
    TArray<FRotator> Aim;
    float Ambient=-1, Night=0, CheckTime=0, SortTime=0;
    bool Dark=false, Preview=false;
    void InitLighting();
    void UpdatePool(float Delta);
    void ApplyNight(float Factor);
};
