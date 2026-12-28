using UnrealBuildTool;
public class RoadSpawner : ModuleRules
{
    public RoadSpawner(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "UnrealEd", "Projects", "ToolMenus", "Slate", "SlateCore",
            "AssetRegistry", "AssetTools", "MeshConversion", "MeshDescription", "StaticMeshDescription", "PhysicsCore" });
    }
}
