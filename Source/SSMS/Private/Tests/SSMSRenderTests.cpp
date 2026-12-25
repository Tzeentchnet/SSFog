// Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSRenderMath.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSSMSPyramidTest, "SSMS.Rendering.Pyramid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSSMSPyramidTest::RunTest(const FString& Parameters)
{
	for (const float Weight : {0.1f, 1.0f, 3.5f, 100.0f})
	{
		SSMS::FPyramidBlend Blend;
		float Normalized = 0.25f;
		float Legacy = Normalized;
		for (int32 Level = 1; Level <= 15; ++Level)
		{
			const float Alpha = Blend.AddFinerLevel(Weight);
			const float Fine = Level % 2 == 0 ? 0.5f : 1.0f;
			Normalized = FMath::Lerp(Fine, Normalized, Alpha);
			Legacy = (Fine + Legacy * (1.0f + Weight)) / (1.0f + 0.735f * Weight);
			TestTrue(TEXT("Normalized blend is convex"), Alpha > 0.0f && Alpha < 1.0f);
			TestTrue(TEXT("Relative mip weights match legacy"), FMath::IsNearlyEqual(Normalized, Legacy / Blend.Gain, 1.e-5f));
			TestEqual(TEXT("Bright uniform input stays bounded"), FMath::Lerp(5000.0f, 5000.0f, Alpha), 5000.0f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSSMSFogRangeTest, "SSMS.Rendering.FogRange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSSMSFogRangeTest::RunTest(const FString& Parameters)
{
	const FVector4f Linear = SSMS::FogParameters(0.1f, 100.0f, 300.0f);
	TestEqual(TEXT("Start in meters"), Linear.Z, 1.0f);
	TestEqual(TEXT("Inverse range"), Linear.W, 0.5f);
	TestEqual(TEXT("Zero width is a step"), SSMS::FogParameters(0, 100, 100).W, 0.0f);
	TestEqual(TEXT("Reversed range is a step"), SSMS::FogParameters(0, 100, 50).W, 0.0f);
	TestEqual(TEXT("Negative start clamped"), SSMS::FogParameters(0, -100, 200).Z, 0.0f);
	return true;
}
#endif
