# Stage 12.M.1 Hotfix 01 — Material graph QA after scene reload

The Windows build log for QA run 20261205-111905-542 passed Release (77),
Headless (53), Node (87), TypeScript and the Vulkan preview suite. The native
assets integration test stopped after the external-texture regression with
`Unknown or stale entity handle`.

The Stage 12.M.1 addition reused `currentId` after `world('load', ...)`.
`World::replace` increments the handle generation on every successful load;
`World::resolve` deliberately rejects handles from a prior generation. This is
correct runtime behavior, not a reason to weaken validation.

The test now matches the reloaded entity by `stableId`, checks that its runtime
ID changed, verifies rejection of the original ID without changing the World,
then uses the new ID for both graph assignments. All existing actual GPU pixel
comparisons, invalid graph rejection and preview isolation checks remain enabled.

Local checks: 87/87 Node tests, JS syntax, material descriptor/graph compiler
executable, World persistence executable, and a standalone native World + graph
compiler reproduction (stale assignment fails, fresh assignment and graph update
succeed). Windows native GPU integration and the interactive Material Editor
remain to be verified by the owner. No runtime source, build script or test
thresholds were changed. Apply over Stage 12.M.1 and run the existing
`Build-And-Run.ps1 -VulkanPreview -Headless` for full acceptance.
