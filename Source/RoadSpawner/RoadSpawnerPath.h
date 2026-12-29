#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoadSpawnerManager.h"
#include "RoadSpawnerPath.generated.h"

UENUM(BlueprintType)
enum class ERoadWidth : uint8
{
    Invalid = 0 UMETA(Hidden),
    Single = 1 UMETA(DisplayName = "Single lane (5.6 m)"),
    Two = 2 UMETA(DisplayName = "Two lanes (10 m)"),
    Four = 4 UMETA(DisplayName = "Four lanes (17.4 m)")
};

UCLASS()
class ARoadSpawnerPath : public AActor
{
    GENERATED_BODY()
public:
    ARoadSpawnerPath();

    UPROPERTY(VisibleAnywhere, Category="Road")
    TObjectPtr<class USplineComponent> Path;

    UPROPERTY(EditAnywhere, Category="Road")
    ERoadWidth Lanes = ERoadWidth::Two;

    UPROPERTY(EditAnywhere, Category="Street Lights")
    FLampOptions StreetLights;
    UFUNCTION(CallInEditor, BlueprintCallable, Category="Road")
    void BakeCurrentLevel();
};
