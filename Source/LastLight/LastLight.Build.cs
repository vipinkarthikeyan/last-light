using UnrealBuildTool;
public class LastLight : ModuleRules
{
    public LastLight(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "AIModule", "AnimationCore", "AnimGraphRuntime", "ProceduralMeshComponent", "Slate", "SlateCore", "RHI", "RenderCore" });
        if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription", "AssetRegistry", "UnrealEd" });
    }
}
