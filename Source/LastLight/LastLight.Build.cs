using UnrealBuildTool;
public class LastLight : ModuleRules
{
    public LastLight(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "AIModule", "AnimationCore", "ProceduralMeshComponent", "Slate", "SlateCore" });
    }
}
