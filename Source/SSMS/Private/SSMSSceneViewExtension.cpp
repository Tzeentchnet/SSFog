// Copyright (C) 2015, 2016 Keijiro Takahashi, OCASM
// UE 5.8 Port Copyright (C) 2026 SSFog Contributors. MIT License.

#include "SSMSSceneViewExtension.h"

#include "Engine/Texture2D.h"
#include "GlobalRenderResources.h"
#include "GlobalShader.h"
#include "HAL/IConsoleManager.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RHIStaticStates.h"
#include "RHITextureReference.h"
#include "SceneTexturesConfig.h"
#include "SceneView.h"
#include "ScreenPass.h"
#include "SSMSRenderMath.h"
#include "SSMSShaders.h"
#include "SSMSWorldSubsystem.h"
#include "TextureResource.h"

namespace
{
	TAutoConsoleVariable<int32> CVarSSMSEnable(
		TEXT("r.SSMS.Enable"),
		-1,
		TEXT("Controls Screen Space Multiple Scattering.\n")
		TEXT(" -1: Driven by active SSMS Fog Component in the world (default)\n")
		TEXT("  0: Force disabled\n")
		TEXT("  1: Force enabled (uses default settings if no component is active)"),
		ECVF_RenderThreadSafe);

	TAutoConsoleVariable<int32> CVarSSMSDebugView(
		TEXT("r.SSMS.DebugView"),
		0,
		TEXT("SSMS debug visualization mode.\n")
		TEXT("  0: Off (default)\n")
		TEXT("  1: Fog Mask (1 - FogFactor)\n")
		TEXT("  2: Fade Ramp adjusted Fog Depth\n")
		TEXT("  3: Final Scattering Blur Buffer"),
		ECVF_RenderThreadSafe);

	ISceneViewExtension::EPostProcessingPass ToPostProcessingPass(ESSMSInjectionStage Stage)
	{
		switch (Stage)
		{
		case ESSMSInjectionStage::BeforeDOF:
			return ISceneViewExtension::EPostProcessingPass::BeforeDOF;
		case ESSMSInjectionStage::AfterDOF:
			return ISceneViewExtension::EPostProcessingPass::AfterDOF;
		case ESSMSInjectionStage::BeforeBloom:
		default:
			return ISceneViewExtension::EPostProcessingPass::MotionBlur;
		}
	}

	int32 ResolveFadeRampMode(
		const FSSMSRenderSettings& Settings,
		FRHITexture* Texture,
		int32& OutAnalyticPresetIndex,
		FRHITexture*& OutFadeRampTextureRHI,
		TConstArrayView<float>& OutCurveLUTView)
	{
		OutFadeRampTextureRHI = GBlackTexture->TextureRHI.GetReference();
		OutAnalyticPresetIndex = static_cast<int32>(ESSMSFadeRampPreset::NonLinear2);

		switch (Settings.Scattering.FadeRampPreset)
		{
		case ESSMSFadeRampPreset::CustomTexture:
			if (Texture)
			{
				OutFadeRampTextureRHI = Texture;
				return 1;
			}
			return 0;

		case ESSMSFadeRampPreset::CustomCurve:
			if (Settings.CustomCurveLUT.Num() == FSSMSRenderSettings::CurveLUTSize)
			{
				OutCurveLUTView = TConstArrayView<float>(Settings.CustomCurveLUT);
				return 2;
			}
			return 0;

		case ESSMSFadeRampPreset::Linear:
		case ESSMSFadeRampPreset::NonLinear1:
		case ESSMSFadeRampPreset::NonLinear2:
		case ESSMSFadeRampPreset::NonLinear3:
		default:
			OutAnalyticPresetIndex = FMath::Clamp(static_cast<int32>(Settings.Scattering.FadeRampPreset), 0, 3);
			return 0;
		}
	}
}

FSSMSSceneViewExtension::FSSMSSceneViewExtension(
	const FAutoRegister& AutoRegister,
	UWorld* InWorld,
	USSMSWorldSubsystem* InSubsystem)
	: FWorldSceneViewExtension(AutoRegister, InWorld)
	, Subsystem(InSubsystem)
{
}

void FSSMSSceneViewExtension::BeginRenderViewFamily(FSceneViewFamily& InViewFamily)
{
	FSSMSRenderSettings Snapshot;
	const int32 EnableCVar = CVarSSMSEnable.GetValueOnGameThread();

	if (EnableCVar == 0)
	{
		Snapshot.bEnabled = false;
	}
	else
	{
		const bool bHasActiveComponent = Subsystem.IsValid() && Subsystem->GetActiveRenderSettings(Snapshot);
		if (!bHasActiveComponent && EnableCVar == 1)
		{
			Snapshot = FSSMSRenderSettings();
			Snapshot.bEnabled = true;
		}
	}

	// Resolve the stable reference in queue order, before any subsequent texture release.
	// The cached snapshot retains only an RHI handle and value data.
	FTextureReference* Ramp = nullptr;
	if (Snapshot.Scattering.FadeRampPreset == ESSMSFadeRampPreset::CustomTexture &&
		IsValid(Snapshot.Scattering.CustomFadeRampTexture))
	{
		Ramp = &Snapshot.Scattering.CustomFadeRampTexture->TextureReference;
	}
	Snapshot.Scattering.CustomFadeRampTexture = nullptr;
	Snapshot.Scattering.CustomFadeRampCurve = nullptr;
	ENQUEUE_RENDER_COMMAND(UpdateSSMSRenderSettings)(
		[WeakThis = AsWeak(), Ramp, MovedSnapshot = MoveTemp(Snapshot)](FRHICommandListImmediate& RHICmdList) mutable
		{
			TSharedPtr<FSSMSSceneViewExtension, ESPMode::ThreadSafe> Pinned =
				StaticCastWeakPtr<FSSMSSceneViewExtension>(WeakThis).Pin();
			if (Pinned.IsValid())
			{
				Pinned->FadeRampTexture_RenderThread = Ramp ? Ramp->TextureReferenceRHI.GetReference() : nullptr;
				Pinned->CachedRenderSettings_RenderThread = MoveTemp(MovedSnapshot);
			}
		});
}

void FSSMSSceneViewExtension::SubscribeToPostProcessingPass(
	EPostProcessingPass Pass,
	const FSceneView& InView,
	FPostProcessingPassDelegateArray& InOutPassCallbacks,
	bool bIsPassEnabled)
{
	if (!CachedRenderSettings_RenderThread.bEnabled || InView.Family == nullptr)
	{
		return;
	}

	const FEngineShowFlags& ShowFlags = InView.Family->EngineShowFlags;
	if (!ShowFlags.PostProcessing || !ShowFlags.Fog || !ShowFlags.Rendering || ShowFlags.HitProxies)
	{
		return;
	}

	if (Pass == ToPostProcessingPass(CachedRenderSettings_RenderThread.InjectionStage))
	{
		InOutPassCallbacks.Add(FPostProcessingPassDelegate::CreateRaw(this, &FSSMSSceneViewExtension::RenderSSMS_RenderThread));
	}
}

FScreenPassTexture FSSMSSceneViewExtension::RenderSSMS_RenderThread(
	FRDGBuilder& GraphBuilder,
	const FSceneView& View,
	const FPostProcessMaterialInputs& Inputs)
{
	check(IsInRenderingThread());

	if (!CachedRenderSettings_RenderThread.bEnabled || !Inputs.SceneTextures.SceneTextures)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	const FSSMSGlobalFogSettings& Fog = CachedRenderSettings_RenderThread.GlobalFog;
	const FSSMSScatteringSettings& Scattering = CachedRenderSettings_RenderThread.Scattering;

	const int32 DebugValue = CVarSSMSDebugView.GetValueOnRenderThread();
	const uint32 DebugViewMode = DebugValue >= 1 && DebugValue <= 3 ? DebugValue : 0;
	const bool bMaskDebug = DebugViewMode == 1 || DebugViewMode == 2;
	const bool bApplyFog = Fog.bApplyGlobalFog && !bMaskDebug;
	const bool bFogOnly = DebugViewMode == 0 && (!Scattering.bEnableScattering || Scattering.Intensity <= 0.0f);
	if ((!Fog.bDistanceFog && !Fog.bHeightFog) || (bFogOnly && !bApplyFog))
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	const FScreenPassTexture SceneColor = FScreenPassTexture::CopyFromSlice(
		GraphBuilder,
		Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
	check(SceneColor.IsValid());

	const FIntPoint ViewSize = SceneColor.ViewRect.Size();
	if (ViewSize.X <= 0 || ViewSize.Y <= 0)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	RDG_EVENT_SCOPE(GraphBuilder, "SSMS");

	FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(View.GetFeatureLevel());
	TShaderMapRef<FScreenPassVS> VertexShader(ShaderMap);
	FRHISamplerState* BilinearClampSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	const FScreenPassViewInfo ScreenPassViewInfo(View);

	// Only the intermediate buffers use local UVs. Preserve offset views for DOF and TSR.
	FScreenPassRenderTarget FinalOutput = Inputs.OverrideOutput;
	if (!FinalOutput.IsValid())
	{
		FinalOutput = FScreenPassRenderTarget::CreateFromInput(
			GraphBuilder, SceneColor, View.GetOverwriteLoadAction(), TEXT("SSMS.Output"));
	}

	// -------------------------------------------------------------------------
	// Pass 1: SSMS Global Fog + Optical Fog Mask
	// -------------------------------------------------------------------------
	FScreenPassRenderTarget FogMaskRT;
	if (!bFogOnly)
	{
		const FRDGTextureDesc Desc = FRDGTextureDesc::Create2D(
			ViewSize, PF_R16F, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FogMaskRT = FScreenPassRenderTarget(GraphBuilder.CreateTexture(Desc, TEXT("SSMS.FogMask")), ERenderTargetLoadAction::ENoAction);
	}

	FScreenPassTexture BaseSceneColor = SceneColor;
	if (bApplyFog && !bFogOnly)
	{
		FRDGTextureDesc FoggedColorDesc = FRDGTextureDesc::Create2D(
			ViewSize,
			SceneColor.Texture->Desc.Format,
			FClearValueBinding::Black,
			TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FRDGTextureRef FoggedColorTexture = GraphBuilder.CreateTexture(FoggedColorDesc, TEXT("SSMS.FoggedSceneColor"));
		BaseSceneColor = FScreenPassTexture(FoggedColorTexture, FIntRect(FIntPoint::ZeroValue, ViewSize));
	}

	{
		// Compute FdotC in double precision (UE Z-up, centimeters -> meters) for LWC safety.
		const double ViewOriginZ = View.ViewMatrices.GetViewOrigin().Z;
		const float FdotC = static_cast<float>((ViewOriginZ - static_cast<double>(Fog.Height)) * 0.01);
		const float StartDistMeters = FMath::Max(Fog.StartDistance, 0.0f) * 0.01f;

		FSSMSGlobalFogPS::FParameters* PassParameters = GraphBuilder.AllocParameters<FSSMSGlobalFogPS::FParameters>();
		PassParameters->View = View.ViewUniformBuffer;
		PassParameters->SceneTexturesStruct = Inputs.SceneTextures.SceneTextures;
		PassParameters->SceneColorTexture = SceneColor.Texture;
		PassParameters->SceneColorSampler = BilinearClampSampler;
		PassParameters->SceneColorViewport = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(SceneColor));
		PassParameters->HeightParams = FVector4f(FdotC, FMath::Clamp(Fog.HeightDensity, 0.001f, 100.0f) * 0.5f, 0, 0);
		PassParameters->DistanceParams = FVector4f(-StartDistMeters, Fog.bExcludeFarPixels ? 1.0f : 0.0f, 0, 0);
		PassParameters->SceneFogParams = SSMS::FogParameters(Fog.FogDensity, Fog.FogStart, Fog.FogEnd);
		PassParameters->SceneFogMode = FIntVector4(static_cast<int32>(Fog.FogMode) + 1, Fog.bUseRadialDistance ? 1 : 0, 0, 0);
		PassParameters->FogColorAndMaxDensity = FVector4f(Fog.FogColor.R, Fog.FogColor.G, Fog.FogColor.B, FMath::Clamp(Fog.MaxDensity, 0.0f, 1.0f));
		PassParameters->FogTintAndEnergyLoss = FVector4f(Fog.FogTint.R, Fog.FogTint.G, Fog.FogTint.B, FMath::Clamp(Fog.EnergyLoss, 0.0f, 100.0f));

		if (bFogOnly)
		{
			PassParameters->RenderTargets[0] = FinalOutput.GetRenderTargetBinding();
		}
		else if (bApplyFog)
		{
			const FScreenPassRenderTarget FoggedColorRT(BaseSceneColor, ERenderTargetLoadAction::ENoAction);
			PassParameters->RenderTargets[0] = FoggedColorRT.GetRenderTargetBinding();
			PassParameters->RenderTargets[1] = FogMaskRT.GetRenderTargetBinding();
		}
		else
		{
			PassParameters->RenderTargets[0] = FogMaskRT.GetRenderTargetBinding();
		}

		FSSMSGlobalFogPS::FPermutationDomain PermutationVector;
		PermutationVector.Set<FSSMSGlobalFogPS::FDistanceFog>(Fog.bDistanceFog);
		PermutationVector.Set<FSSMSGlobalFogPS::FHeightFog>(Fog.bHeightFog);
		PermutationVector.Set<FSSMSGlobalFogPS::FOutput>(bFogOnly ? FSSMSGlobalFogPS::ColorOnly :
			(bApplyFog ? FSSMSGlobalFogPS::ColorAndMask : FSSMSGlobalFogPS::MaskOnly));

		TShaderMapRef<FSSMSGlobalFogPS> PixelShader(ShaderMap, PermutationVector);

		AddDrawScreenPass(
			GraphBuilder,
			RDG_EVENT_NAME("SSMS.GlobalFog"),
			ScreenPassViewInfo,
			FScreenPassTextureViewport(bFogOnly ? FinalOutput : FogMaskRT),
			FScreenPassTextureViewport(SceneColor),
			VertexShader,
			PixelShader,
			PassParameters);
	}

	if (bFogOnly)
	{
		return FinalOutput;
	}

	// -------------------------------------------------------------------------
	// Pass 2: SSMS Multiple Scattering Mip Pyramid
	// -------------------------------------------------------------------------
	int32 PrefilterWidth = ViewSize.X;
	int32 PrefilterHeight = ViewSize.Y;
	if (!Scattering.bHighQuality)
	{
		PrefilterWidth = FMath::Max(1, PrefilterWidth / 2);
		PrefilterHeight = FMath::Max(1, PrefilterHeight / 2);
	}

	const float ClampedRadius = FMath::Clamp(Scattering.Radius, 1.0f, 7.0f);
	const float LogH = FMath::Log2(static_cast<float>(FMath::Max(PrefilterHeight, 1))) + ClampedRadius - 8.0f;
	const int32 LogHI = FMath::FloorToInt(LogH);
	const int32 RequestedIterations = FMath::Clamp(LogHI, 1, 16);
	const float SampleScale = 0.5f + LogH - static_cast<float>(LogHI);

	int32 FadePresetIndex = 0;
	FRHITexture* FadeRampTextureRHI = GBlackTexture->TextureRHI.GetReference();
	TConstArrayView<float> CurveLUTView;
	const int32 FadeRampMode = DebugViewMode == 1 ? 0 : ResolveFadeRampMode(
		CachedRenderSettings_RenderThread,
		FadeRampTexture_RenderThread.GetReference(),
		FadePresetIndex,
		FadeRampTextureRHI,
		CurveLUTView);

	FRDGBufferSRVRef FadeRampLUTSRV = nullptr;
	if (FadeRampMode == 2)
	{
		FadeRampLUTSRV = GraphBuilder.CreateSRV(CreateStructuredBuffer(GraphBuilder, TEXT("SSMS.FadeRampLUT"), CurveLUTView));
	}
	const auto BindMaskAndRamp = [&](auto* Parameters)
	{
		Parameters->FogMaskTexture = FogMaskRT.Texture;
		Parameters->FogMaskSampler = BilinearClampSampler;
		Parameters->FadeRampTexture = FadeRampTextureRHI;
		Parameters->FadeRampSampler = BilinearClampSampler;
		Parameters->FadeRampLUT = FadeRampLUTSRV;
	};

	if (bMaskDebug)
	{
		auto* Parameters = GraphBuilder.AllocParameters<FSSMSMaskDebugPS::FParameters>();
		BindMaskAndRamp(Parameters);
		Parameters->FadePresetIndex = FadePresetIndex;
		Parameters->RenderTargets[0] = FinalOutput.GetRenderTargetBinding();
		FSSMSMaskDebugPS::FPermutationDomain Permutation;
		Permutation.Set<FSSMSMaskDebugPS::FFadeRampMode>(FadeRampMode);
		TShaderMapRef<FSSMSMaskDebugPS> PixelShader(ShaderMap, Permutation);
		AddDrawScreenPass(GraphBuilder, RDG_EVENT_NAME("SSMS.MaskDebug"), ScreenPassViewInfo,
			FScreenPassTextureViewport(FinalOutput), FScreenPassTextureViewport(FogMaskRT),
			VertexShader, PixelShader, Parameters);
		return FinalOutput;
	}

	// 2A. Prefilter Pass
	FScreenPassTexture Prefiltered;
	{
		const FIntPoint PrefilterSize(PrefilterWidth, PrefilterHeight);
		FRDGTextureDesc PrefilterDesc = FRDGTextureDesc::Create2D(
			PrefilterSize,
			PF_FloatRGBA,
			FClearValueBinding::Black,
			TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FRDGTextureRef PrefilterTexture = GraphBuilder.CreateTexture(PrefilterDesc, TEXT("SSMS.Prefilter"));
		const FScreenPassRenderTarget PrefilterRT(PrefilterTexture, FIntRect(FIntPoint::ZeroValue, PrefilterSize), ERenderTargetLoadAction::ENoAction);
		Prefiltered = PrefilterRT;

		const float LinearThreshold = FMath::Max(Scattering.Threshold, 0.0f);
		const float Knee = LinearThreshold * FMath::Clamp(Scattering.SoftKnee, 0.0f, 1.0f) + 1e-5f;
		const float PrefilterOffset = (!Scattering.bHighQuality && Scattering.bAntiFlicker) ? -0.5f : 0.0f;

		FSSMSPrefilterPS::FParameters* PassParameters = GraphBuilder.AllocParameters<FSSMSPrefilterPS::FParameters>();
		PassParameters->View = View.ViewUniformBuffer;
		PassParameters->InputTexture = BaseSceneColor.Texture;
		PassParameters->InputSampler = BilinearClampSampler;
		PassParameters->Input = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(BaseSceneColor));
		BindMaskAndRamp(PassParameters);
		PassParameters->ThresholdCurve = FVector4f(LinearThreshold - Knee, Knee * 2.0f, 0.25f / Knee, LinearThreshold);
		PassParameters->PrefilterParams = FVector4f(PrefilterOffset, static_cast<float>(FadePresetIndex), 0.0f, 0.0f);
		PassParameters->BlurTint = FVector4f(Scattering.BlurTint.R, Scattering.BlurTint.G, Scattering.BlurTint.B, Scattering.BlurTint.A);
		PassParameters->RenderTargets[0] = PrefilterRT.GetRenderTargetBinding();

		FSSMSPrefilterPS::FPermutationDomain PermutationVector;
		PermutationVector.Set<FSSMSPrefilterPS::FAntiFlicker>(Scattering.bAntiFlicker);
		PermutationVector.Set<FSSMSPrefilterPS::FFadeRampMode>(FadeRampMode);
		TShaderMapRef<FSSMSPrefilterPS> PixelShader(ShaderMap, PermutationVector);

		AddDrawScreenPass(
			GraphBuilder,
			RDG_EVENT_NAME("SSMS.Prefilter %dx%d", PrefilterSize.X, PrefilterSize.Y),
			ScreenPassViewInfo,
			FScreenPassTextureViewport(PrefilterRT),
			FScreenPassTextureViewport(BaseSceneColor),
			VertexShader,
			PixelShader,
			PassParameters);
	}

	// 2B. Downsample Mip Pyramid
	TArray<FScreenPassTexture, TInlineAllocator<16>> BlurBuffer1;
	FScreenPassTexture Last = Prefiltered;

	for (int32 Level = 0; Level < RequestedIterations; ++Level)
	{
		if (Level > 0 && Last.ViewRect.Width() <= 1 && Last.ViewRect.Height() <= 1)
		{
			break;
		}

		const FIntPoint MipSize(
			FMath::Max(1, Last.ViewRect.Width() / 2),
			FMath::Max(1, Last.ViewRect.Height() / 2));

		FRDGTextureDesc MipDesc = FRDGTextureDesc::Create2D(
			MipSize,
			PF_FloatRGBA,
			FClearValueBinding::Black,
			TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FRDGTextureRef MipTexture = GraphBuilder.CreateTexture(MipDesc, TEXT("SSMS.Downsample"));
		const FScreenPassRenderTarget MipRT(MipTexture, FIntRect(FIntPoint::ZeroValue, MipSize), ERenderTargetLoadAction::ENoAction);

		FSSMSDownsamplePS::FParameters* PassParameters = GraphBuilder.AllocParameters<FSSMSDownsamplePS::FParameters>();
		PassParameters->View = View.ViewUniformBuffer;
		PassParameters->InputTexture = Last.Texture;
		PassParameters->InputSampler = BilinearClampSampler;
		PassParameters->Input = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Last));
		PassParameters->RenderTargets[0] = MipRT.GetRenderTargetBinding();

		FSSMSDownsamplePS::FPermutationDomain PermutationVector;
		PermutationVector.Set<FSSMSDownsamplePS::FAntiFlicker>((Level == 0) && Scattering.bAntiFlicker);
		TShaderMapRef<FSSMSDownsamplePS> PixelShader(ShaderMap, PermutationVector);

		AddDrawScreenPass(
			GraphBuilder,
			RDG_EVENT_NAME("SSMS.Downsample[%d] %dx%d", Level, MipSize.X, MipSize.Y),
			ScreenPassViewInfo,
			FScreenPassTextureViewport(MipRT),
			FScreenPassTextureViewport(Last),
			VertexShader,
			PixelShader,
			PassParameters);

		BlurBuffer1.Add(MipRT);
		Last = MipRT;
	}

	// 2C. Upsample & Combine Loop
	const int32 ActualIterations = BlurBuffer1.Num();
	const float BlurWeight = FMath::Clamp(Scattering.BlurWeight, 0.1f, 100.0f);
	SSMS::FPyramidBlend Blend;
	for (int32 Level = ActualIterations - 2; Level >= 0; --Level)
	{
		const FScreenPassTexture& BaseTex = BlurBuffer1[Level];
		const FIntPoint UpsampleSize = BaseTex.ViewRect.Size();

		FRDGTextureDesc UpsampleDesc = FRDGTextureDesc::Create2D(
			UpsampleSize,
			PF_FloatRGBA,
			FClearValueBinding::Black,
			TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FRDGTextureRef UpsampleTexture = GraphBuilder.CreateTexture(UpsampleDesc, TEXT("SSMS.Upsample"));
		const FScreenPassRenderTarget UpsampleRT(UpsampleTexture, FIntRect(FIntPoint::ZeroValue, UpsampleSize), ERenderTargetLoadAction::ENoAction);

		FSSMSUpsamplePS::FParameters* PassParameters = GraphBuilder.AllocParameters<FSSMSUpsamplePS::FParameters>();
		PassParameters->InputTexture = Last.Texture;
		PassParameters->InputSampler = BilinearClampSampler;
		PassParameters->Input = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Last));
		PassParameters->BaseTexture = BaseTex.Texture;
		PassParameters->BaseSampler = BilinearClampSampler;
		PassParameters->Base = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(BaseTex));
		PassParameters->SampleScaleAndBlend = FVector2f(SampleScale, Blend.AddFinerLevel(BlurWeight));
		PassParameters->RenderTargets[0] = UpsampleRT.GetRenderTargetBinding();

		FSSMSUpsamplePS::FPermutationDomain PermutationVector;
		PermutationVector.Set<FSSMSUpsamplePS::FHighQuality>(Scattering.bHighQuality);
		TShaderMapRef<FSSMSUpsamplePS> PixelShader(ShaderMap, PermutationVector);

		AddDrawScreenPass(
			GraphBuilder,
			RDG_EVENT_NAME("SSMS.Upsample[%d] %dx%d", Level, UpsampleSize.X, UpsampleSize.Y),
			ScreenPassViewInfo,
			FScreenPassTextureViewport(UpsampleRT),
			FScreenPassTextureViewport(Last),
			VertexShader,
			PixelShader,
			PassParameters);

		Last = UpsampleRT;
	}

	// 2D. Final Combine Pass
	{
		FSSMSFinalCombinePS::FParameters* PassParameters = GraphBuilder.AllocParameters<FSSMSFinalCombinePS::FParameters>();
		PassParameters->InputTexture = Last.Texture;
		PassParameters->InputSampler = BilinearClampSampler;
		PassParameters->Input = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Last));
		PassParameters->BaseTexture = BaseSceneColor.Texture;
		PassParameters->BaseSampler = BilinearClampSampler;
		PassParameters->Base = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(BaseSceneColor));
		BindMaskAndRamp(PassParameters);
		PassParameters->CombineParams = FVector4f(
			SampleScale,
			FMath::Max(Scattering.ScatteringGain, 0.0f) * (Scattering.bLegacyGain ? Blend.Gain / ClampedRadius : 1.0f),
			FMath::Clamp(Scattering.Intensity, 0.0f, 1.0f),
			static_cast<float>(FadePresetIndex));
		PassParameters->DebugViewMode = DebugViewMode;
		PassParameters->RenderTargets[0] = FinalOutput.GetRenderTargetBinding();

		FSSMSFinalCombinePS::FPermutationDomain PermutationVector;
		PermutationVector.Set<FSSMSFinalCombinePS::FHighQuality>(Scattering.bHighQuality);
		PermutationVector.Set<FSSMSFinalCombinePS::FFadeRampMode>(FadeRampMode);
		TShaderMapRef<FSSMSFinalCombinePS> PixelShader(ShaderMap, PermutationVector);

		AddDrawScreenPass(
			GraphBuilder,
			RDG_EVENT_NAME("SSMS.FinalCombine %dx%d", FinalOutput.ViewRect.Width(), FinalOutput.ViewRect.Height()),
			ScreenPassViewInfo,
			FScreenPassTextureViewport(FinalOutput),
			FScreenPassTextureViewport(Last),
			VertexShader,
			PixelShader,
			PassParameters);
	}

	return FinalOutput;
}
