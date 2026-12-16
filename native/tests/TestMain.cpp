// Phantasm - native self-tests: the runner. Each unit's test file defines a Run<Unit>Tests() called from here.

#include "TestHarness.h"

#include <cstdio>

namespace Phantasm::Tests
{
    void RunActorCollectCoreTests();
    void RunAsciiTextTests();
    void RunCastingArtCoreTests();
    void RunCompanionCutoutCoreTests();
    void RunControllerKeysCoreTests();
    void RunFaceAimCoreTests();
    void RunFaceMorphCoreTests();
    void RunHkxPackfileCoreTests();
    void RunImageHostProbeCoreTests();
    void RunItemCollectCoreTests();
    void RunLastCaptureCoreTests();
    void RunLiveNeuralCoreTests();
    void RunLivePhysicsCoreTests();
    void RunLiveTextureCacheCoreTests();
    void RunLiveViewBudgetCoreTests();
    void RunLiveViewLifecycleCoreTests();
    void RunLiveViewSizingCoreTests();
    void RunFreezeCoreTests();
    void RunMannequinClipCoreTests();
    void RunMannequinCollisionCoreTests();
    void RunMembraneCoreTests();
    void RunMannequinPhysicsCoreTests();
    void RunMannequinSpringCoreTests();
    void RunMirrorCameraCoreTests();
    void RunMirrorLightingCoreTests();
    void RunNeuralLayerCoreTests();
    void RunNeuralSettingsCoreTests();
    void RunNeuralSourceCoreTests();
    void RunNeuralStillCoreTests();
    void RunSettingsCoreTests();
    void RunNifParticleCoreTests();
    void RunPenetrationFitCoreTests();
    void RunPresentHandoffCoreTests();
    void RunRendererFxCoreTests();
    void RunRendererMaterialCoreTests();
    void RunRestPoseCoreTests();
    void RunShaderContractCoreTests();
    void RunStillPipelineTests();
    void RunStillReadbackTests();
    void RunStillShotCoreTests();
    void RunViewRegistryCoreTests();
}

int main()
{
    using namespace Phantasm::Tests;
    RunActorCollectCoreTests();
    RunAsciiTextTests();
    RunCastingArtCoreTests();
    RunCompanionCutoutCoreTests();
    RunControllerKeysCoreTests();
    RunFaceAimCoreTests();
    RunFaceMorphCoreTests();
    RunHkxPackfileCoreTests();
    RunImageHostProbeCoreTests();
    RunItemCollectCoreTests();
    RunLastCaptureCoreTests();
    RunLiveNeuralCoreTests();
    RunLivePhysicsCoreTests();
    RunLiveTextureCacheCoreTests();
    RunLiveViewBudgetCoreTests();
    RunLiveViewLifecycleCoreTests();
    RunLiveViewSizingCoreTests();
    RunFreezeCoreTests();
    RunMannequinClipCoreTests();
    RunMannequinCollisionCoreTests();
    RunMembraneCoreTests();
    RunMannequinPhysicsCoreTests();
    RunMannequinSpringCoreTests();
    RunMirrorCameraCoreTests();
    RunMirrorLightingCoreTests();
    RunNeuralLayerCoreTests();
    RunNeuralSettingsCoreTests();
    RunNeuralSourceCoreTests();
    RunNeuralStillCoreTests();
    RunSettingsCoreTests();
    RunNifParticleCoreTests();
    RunPenetrationFitCoreTests();
    RunPresentHandoffCoreTests();
    RunRendererFxCoreTests();
    RunRendererMaterialCoreTests();
    RunRestPoseCoreTests();
    RunShaderContractCoreTests();
    RunStillPipelineTests();
    RunStillReadbackTests();
    RunStillShotCoreTests();
    RunViewRegistryCoreTests();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
