# Completion Pack 01 — Hotfix 01: Vulkan pipeline layout

## Failure
Windows QA 20261205-165927-211 passed CMake and Release compilation, then all three Vulkan HWND GPU tests failed in `vkCreatePipelineLayout` with `pSetLayouts[1] Invalid VkDescriptorSetLayout Object` and SEGFAULT. The original `StratumEngine(3).zip` already contained the defect.

## Fix
`tools/VulkanPreview/preview_device.hpp`: the scene pipeline uses two descriptor set layouts (lighting/shadows, material textures), but postprocessing uses one (HDR image). Previously the scene create-info was reused with a new pointer and the old count of two. This read beyond the one-element layout list. Scene and postprocessing now have separate value-initialized create-info objects, independent push constant ranges, and `std::array` descriptor lists with counts derived from their sizes. Shadow remains descriptor-free. The existing shader interfaces, descriptor allocations, texture settings and draw submission are unchanged. The unified build script already fingerprints this header, so no build-script changes are necessary.

## Verification
- Isolated C++20 reproduction using actual initializer statements extracted from the previous and corrected header and bundled SDL Vulkan headers. A mock `vkCreatePipelineLayout` checks descriptor count, handle order, push constant ranges and stage flags. Previous code fails with expected 1, got 2; corrected code passes 100 cycles (300 layout calls). This is not a physical GPU test.
- Node.js: 109/109 PASS locally.
- Actual Windows Vulkan validation, Release/Headless CTest, Native Assets and HWND checks: pending rerun. Existing GPU tests are preserved, not weakened.

## Install
Apply on top of Completion Pack 01, then execute the existing `Build-And-Run.ps1 -VulkanPreview -Headless` from the project root. Do not advance to Pack 02 until the build and editor have passed acceptance.
