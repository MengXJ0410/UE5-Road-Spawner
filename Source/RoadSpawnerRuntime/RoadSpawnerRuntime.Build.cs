using UnrealBuildTool;
public class RoadSpawnerRuntime : ModuleRules
{
    public RoadSpawnerRuntime(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        if (target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
    }
}
