---
name: build-and-test
description: Fast incremental Release build, full CTest verification (including D3D12 Zero-Copy + Auto-FP16 GPU tests), and deploying ai.exe to dist/AiVision/AiVision.exe. Use when building, testing, or benchmarking AiVision C++ changes.
---

# Build & Test Workflow (DirectML / CUDA)

## 1. Fast Incremental Rebuild
- **DirectML (AMD / Intel / Windows GPU):**
  Run `.\build_no-options.bat -Backend DML` or build directly with Ninja/CMake via VS Developer environment (`vcvars64.bat`):
  `cmake --build "C:\sunone_aimbot_2\build\dml" --config Release`
- **CUDA + TensorRT (NVIDIA):**
  `.\build_no-options.bat -Backend CUDA`

## 2. Full Test Suite
Run all 8 CTest targets in `build\dml`:
```powershell
ctest --test-dir "C:\sunone_aimbot_2\build\dml" -C Release --output-on-failure
```

Key targeted tests:
- `input_runtime_tests` — run after editing `AimbotTarget`, `aim_kalman.h`, or `mouse_thread_loop.cpp`.
- `dml_gpu_context_tests [model.onnx] [--bench 200]` — verifies `D3D12 Upload`, `D3D11 -> D3D12 Zero-Copy`, `Resize 640->320`, and `OnnxFp16Converter` (`Auto-FP16`) accuracy and FPS on hardware.
- `node_graph_tests`, `node_config_bridge_tests`, `vision_outputs_tests`, `node_editor_input_tests`, `workflow_mcp_protocol_regressions`, `overlay_window_geometry_regressions`.

## 3. Deploy Local Binary
Stop any running `AiVision` process if updating in place, then copy `build\dml\Release\ai.exe` to `dist\AiVision\AiVision.exe`.
