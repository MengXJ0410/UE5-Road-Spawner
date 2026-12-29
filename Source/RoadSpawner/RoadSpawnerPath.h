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

    UPROPERTY(VisibleAnywhere, Category="Road", meta=(ToolTip="编辑道路中心线。单车道默认沿绘制方向在右侧布灯。"))
    TObjectPtr<class USplineComponent> Path;

    UPROPERTY(EditAnywhere, Category="Road", meta=(ToolTip="选择车道数，同时决定道路宽度、默认路灯间距和布灯侧别。"))
    ERoadWidth Lanes = ERoadWidth::Two;

    UPROPERTY(EditAnywhere, Category="Street Lights", meta=(ToolTip="单独设置这条样条道路的路灯。修改后点击 Bake Current Level 重新生成。"))
    FLampOptions StreetLights;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="按道路绘制方向选择左右侧。单车道不生成护栏。"))
    EGuardrailSide GuardrailSide=EGuardrailSide::Inherit;

    UFUNCTION(CallInEditor, BlueprintCallable, Category="Road", meta=(ToolTip="重新生成当前关卡内所有样条道路、标线和自动路灯。只调整全局路灯参数时可用管理器单独重建路灯。"))
    void BakeCurrentLevel();
};
