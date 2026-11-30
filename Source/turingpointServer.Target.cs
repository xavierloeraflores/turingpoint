using UnrealBuildTool;

public class turingpointServerTarget : TargetRules
{
	public turingpointServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("turingpoint");
	}
}
