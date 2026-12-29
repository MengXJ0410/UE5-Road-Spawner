#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoadSpawnerManager.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class USpotLightComponent;

UENUM(BlueprintType)
enum class EGuardrailSide : uint8
{
    Inherit UMETA(DisplayName="跟随全局"),
    Both UMETA(DisplayName="双侧"),
    Left UMETA(DisplayName="仅左侧"),
    Right UMETA(DisplayName="仅右侧"),
    Off UMETA(DisplayName="关闭")
};

USTRUCT(BlueprintType)
struct ROADSPAWNERRUNTIME_API FLampOptions
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ToolTip="只控制这条路是否布灯。关闭后重新生成，其他道路不受影响。")) bool bEnabled = true;
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ToolTip="仅用于单车道。沿道路绘制方向，默认在右侧布灯，勾选后改为左侧。")) bool bFlipSingleSide = false;
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ClampMin="0",Units="m",ToolTip="这条路同侧两盏灯的目标间距（米）。填 0 沿用全局设置，最小有效间距为 5 米。")) float Spacing = 0;
    UPROPERTY(EditAnywhere, Category="Lights", meta=(ClampMin="0",ClampMax="3",ToolTip="这条路的灯杆整体缩放倍数。填 0 沿用对应车道的默认大小，填 1 使用模型原始大小。")) float Scale = 0;
};

USTRUCT(BlueprintType)
struct ROADSPAWNERRUNTIME_API FLampRoute
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="按道路绘制方向选择左右侧。单车道不生成护栏。"))
    EGuardrailSide GuardrailSide=EGuardrailSide::Inherit;
    UPROPERTY(EditAnywhere, Category="Road", meta=(ToolTip="道路名称。重新导入时按名称匹配已有设置，改名可能导致设置丢失。")) FString RoadName;
    UPROPERTY(EditAnywhere, Category="Road", meta=(ToolTip="车道数。支持 1、2、4，决定布灯侧别、默认间距和模型大小。")) int32 Lanes = 2;
    UPROPERTY(EditAnywhere, Category="Road", meta=(ToolTip="展开可单独设置这条路的布灯开关、间距、大小和单车道布灯侧。")) FLampOptions Options;
    UPROPERTY(BlueprintReadWrite,Category="Road", meta=(ToolTip="道路中心线的世界坐标点（厘米）。点的顺序决定道路方向，建议通过道路规划工具修改。")) TArray<FVector> Points;
};

UCLASS(HideCategories=(RoadImportData))
class ROADSPAWNERRUNTIME_API ARoadSpawnerManager : public AActor
{
    GENERATED_BODY()
public:
    ARoadSpawnerManager();

    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="总开关。修改后点击 Rebuild Guardrails，关闭时只清理自动护栏。"))
    bool bEnableGuardrails=true;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="双车道默认使用三横杆护栏。左右以道路绘制方向为准，跟随全局等同双侧。"))
    EGuardrailSide TwoLaneGuardrails=EGuardrailSide::Both;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="双车道加装第四根横杆，并加高立柱和碰撞。修改后点击 Rebuild Guardrails。"))
    bool bTwoLaneFourthRail=false;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ToolTip="四车道默认使用双波梁护栏。左右以道路绘制方向为准，跟随全局等同双侧。"))
    EGuardrailSide FourLaneGuardrails=EGuardrailSide::Both;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ClampMin="-150",ClampMax="250",UIMin="-150",UIMax="250",ForceUnits="cm",ToolTip="双车道护栏立柱中心相对铺装外缘的偏移（厘米）。负数向外，正数向内。修改后点击 Rebuild Guardrails。"))
    float TwoLaneGuardrailInset=20.f;
    UPROPERTY(EditAnywhere,Category="Guardrails",meta=(ClampMin="-150",ClampMax="250",UIMin="-150",UIMax="250",ForceUnits="cm",ToolTip="四车道护栏立柱中心相对铺装外缘的偏移（厘米）。负数向外，正数向内。修改后点击 Rebuild Guardrails。"))
    float FourLaneGuardrailInset=20.f;
    // Legacy shared inset in metres. Only read when loading older maps.
    UPROPERTY() float GuardrailInset_DEPRECATED=-1.f;
    virtual void PostLoad() override;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Guardrails",meta=(ToolTip="仅重新生成护栏，保留路面、标线和路灯。"))
    void RebuildGuardrails();
    UPROPERTY(BlueprintReadOnly,Category="Guardrails") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> TubePosts;
    UPROPERTY(BlueprintReadOnly,Category="Guardrails") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> TubeRails;
    UPROPERTY(BlueprintReadOnly,Category="Guardrails") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> WavePosts;
    UPROPERTY(BlueprintReadOnly,Category="Guardrails") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> WaveRails;
    UPROPERTY(BlueprintReadOnly,Category="Guardrails") TObjectPtr<UHierarchicalInstancedStaticMeshComponent> WaveTerminals;

    UPROPERTY(EditAnywhere, Category="Street Lights", meta=(ToolTip="全局布灯开关。取消勾选后点击 Rebuild Street Lights 清除自动路灯，并停止后续自动布灯。")) bool bEnableStreetLights = true;
    UPROPERTY(EditAnywhere, Category="Street Lights", meta=(ToolTip="全部道路共用的路灯模型。更换后点击 Rebuild Street Lights，检查灯头与光源是否对齐。")) TObjectPtr<UStaticMesh> StreetLightMesh;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m",ToolTip="单车道同侧路灯的目标间距（米）。数值越小，路灯越密。修改后需重建路灯。")) float SingleLaneSpacing=24;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m",ToolTip="双车道同一侧路灯的目标间距（米）。两侧成对布置，街段内均分。修改后需重建路灯。")) float TwoLaneSpacing=32;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="5",Units="m",ToolTip="四车道同一侧路灯的目标间距（米）。两侧成对布置，街段内均分。修改后需重建路灯。")) float FourLaneSpacing=40;
    UPROPERTY(EditAnywhere, Category="Placement", meta=(ClampMin="0.1", ClampMax="3", ToolTip="单车道路灯的默认大小倍数。1 为原始大小，修改后点击 Rebuild Street Lights。单条道路的 Scale 优先。"))
    float SingleLaneLampScale = 0.8f;
    UPROPERTY(EditAnywhere, Category="Placement", meta=(ClampMin="0.1", ClampMax="3", ToolTip="双车道路灯的默认大小倍数。1 为原始大小，修改后点击 Rebuild Street Lights。单条道路的 Scale 优先。"))
    float TwoLaneLampScale = 1.0f;
    UPROPERTY(EditAnywhere, Category="Placement", meta=(ClampMin="0.1", ClampMax="3", ToolTip="四车道路灯的默认大小倍数。1 为原始大小，修改后点击 Rebuild Street Lights。单条道路的 Scale 优先。"))
    float FourLaneLampScale = 1.2f;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="0",Units="m",ToolTip="路口附近与其他道路边缘的最小避让距离（米）。增大会跳过更多灯位。修改后需重建路灯。")) float JunctionClearance=8;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="0",ClampMax="2",Units="m",ToolTip="灯杆底座从路面外缘向外偏移的距离（米）。过大可能超出路肩，导致灯位被跳过。")) float RoadEdgeOffset=.45f;
    UPROPERTY(EditAnywhere, Category="Placement",meta=(ClampMin="4.5",ClampMax="20",Units="m",ToolTip="街段首尾灯杆距斑马线外缘的目标距离（米）。增大可留出更多过街空间，短街段可能合并为一组灯。")) float CrosswalkSetback=5;
    UPROPERTY(EditAnywhere, Category="Lighting", meta=(ToolTip="运行时按环境亮度自动开关路灯。关闭后灯光渐灭，灯杆保留。")) bool bAutomaticLighting=true;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",ToolTip="环境亮度低于此值时开灯。数值越大，天色稍暗就会亮灯。关灯阈值高出 15%，可减少反复开关。")) float AmbientThreshold=.25f;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",ToolTip="单盏近景聚光灯的亮度（流明）。也会按比例调整远处的路面光斑和灯头光晕。")) float LightIntensity=36;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="0",ClampMax="79",Units="deg",ToolTip="近景中心亮区的半角。调大可扩大亮区，实际值会限制在外锥角以内。"))
    float InnerConeAngle = 35;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="1",ClampMax="80",Units="deg",ToolTip="近景照射范围的半角。调大可让光线散得更开，亮度也会分散。"))
    float OuterConeAngle = 65;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="1",ClampMax="100",Units="m",ToolTip="真实光源的衰减半径。越大照得越远，开销也可能增加。高灯杆会自动保留照到路面的最小半径。"))
    float AttenuationRadius = 23;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="1",ClampMax="60",Units="m",ToolTip="模拟光斑横跨道路的宽度。标准灯杆按此值显示，其他尺寸同比缩放。"))
    float GroundLightWidth = 14;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="1",ClampMax="100",Units="m",ToolTip="模拟光斑沿道路的长度。增大可缩小相邻光斑之间的暗区，随灯杆大小缩放。"))
    float GroundLightLength = 26;
    UPROPERTY(EditAnywhere, Category="Light Distribution", meta=(ClampMin="0",ClampMax="1",ToolTip="模拟光斑边缘的柔和程度。数值越大，边缘越柔和，中心亮度保持不变。"))
    float GroundLightSoftness = 0.75f;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="1000",ClampMax="12000",ToolTip="近景聚光灯的色温（K）。数值越低越偏暖黄，越高越偏冷白。远景模拟光保持暖色。")) float LightTemperature=3500;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",Units="s",ToolTip="昼夜切换时，路灯从全灭到全亮或从全亮到全灭所需的秒数。填 0 立即切换。")) float FadeDuration=3;
    UPROPERTY(EditAnywhere, Category="Performance",meta=(ClampMin="0",ClampMax="128",ToolTip="同时启用的真实聚光灯数量上限。调低可减轻显卡负担，超出预算的路灯使用模拟照明。")) int32 MaxActiveLights=32;
    UPROPERTY(EditAnywhere, Category="Performance",meta=(ClampMin="0",ClampMax="1000",Units="m",ToolTip="真实聚光灯距相机的最大距离（米）。从该距离的 70% 开始逐渐转为模拟照明。")) float LightDistance=120;
    UPROPERTY(EditAnywhere, Category="Performance", meta=(ToolTip="开启后远处灯杆自动简化模型。关闭后始终使用最高细节，可能增加渲染开销。修改后需重建路灯。")) bool bEnableDistanceLOD=true;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",ToolTip="模拟路面光斑的亮度。过亮时调低可让标线更清晰，填 0 关闭模拟光斑。")) float DistantGroundStrength=.008f;
    UPROPERTY(EditAnywhere, Category="Lighting",meta=(ClampMin="0",ToolTip="远处灯头周围的光晕强度。调高可让远景灯光更醒目，填 0 关闭光晕。")) float DistantHaloStrength=.15f;
    UPROPERTY(BlueprintReadOnly, Category="Output", meta=(ToolTip="自动生成的灯杆实例集合。重建路灯会替换其中的实例。")) TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Poles;

#if WITH_EDITORONLY_DATA
    UPROPERTY(EditAnywhere,Category="Placement",meta=(TitleProperty="RoadName",ToolTip="按路名展开 Options 可单独调整已导入道路的路灯。修改后点击 Rebuild Street Lights。")) TArray<FLampRoute> ImportedRoutes;
    UPROPERTY() TArray<FLampRoute> BakedRoutes;
    UPROPERTY() TObjectPtr<UStaticMesh> ThreeRails;
    UPROPERTY() TObjectPtr<UStaticMesh> ThreePost;
    UPROPERTY() TObjectPtr<UStaticMesh> FourRails;
    UPROPERTY() TObjectPtr<UStaticMesh> FourPost;
    // Endpoint pairs in XY centimetres. Z stores the exclusion radius.
    UPROPERTY() TArray<FVector> BakedWalks;
    UPROPERTY(EditAnywhere,Category="RoadImportData", meta=(ToolTip="自动导入的过街避让数据。每两个点为一组，Z 存放避让半径，建议通过道路规划工具更新。")) TArray<FVector> ImportedWalks;
#endif
    UFUNCTION(BlueprintCallable,Category="Lighting", meta=(ToolTip="设置环境亮度，供昼夜或天气系统调用。传入负数可恢复场景自动检测。")) void SetAmbientBrightness(float Value);
    UFUNCTION(BlueprintPure,Category="Lighting", meta=(ToolTip="获取当前亮灯比例。0 表示全灭，1 表示全亮。")) float GetNightFactor() const { return Night; }
    UFUNCTION(BlueprintPure,Category="Lighting", meta=(ToolTip="获取当前启用的真实聚光灯数量。模拟光斑和光晕不计入。")) int32 GetActiveLightCount() const;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights", meta=(ToolTip="按当前设置重新生成路灯。保留路面、标线和手动摆放的灯，检查效果后请保存关卡。")) void RebuildStreetLights();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights", meta=(ToolTip="临时清除自动生成的路灯。下次重建会按设置恢复，若需持续禁用请关闭 Enable Street Lights。")) void ClearStreetLights();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights", meta=(ToolTip="在编辑器中预览开灯效果。太阳、天空和曝光保持不变，点击 Preview Day 可退出预览。")) void PreviewNight();
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Street Lights", meta=(ToolTip="关闭路灯夜间预览。保留灯杆和运行时自动照明设置。")) void PreviewDay();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual bool ShouldTickIfViewportsOnly() const override { return Preview; }
private:
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<USpotLightComponent>> Lights;
    UPROPERTY(Transient,DuplicateTransient) TObjectPtr<class UInstancedStaticMeshComponent> Ground;
    UPROPERTY(Transient,DuplicateTransient) TObjectPtr<class UInstancedStaticMeshComponent> Halos;
    UPROPERTY() TObjectPtr<UStaticMesh> Quad;
    UPROPERTY() TObjectPtr<class UMaterialInterface> GroundMaterial;
    UPROPERTY() TObjectPtr<class UMaterialInterface> HaloMaterial;
    void BuildDistantLighting();
    TArray<int32> Assigned;
    TArray<float> Targets;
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
