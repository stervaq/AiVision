# AGENTS.md - AiVision

## Overview
AiVision is a Windows x64 C++17 real-time Computer Vision and AI workflow engine supporting dual GPU backends: CUDA + TensorRT and DirectML + ONNX Runtime (with native D3D12 Compute zero-copy preprocessing and automatic FP16 model caching).

## Repository Map
- `sunone_aimbot_2/capture/` - Frame capture (WinRT, DXGI Desktop Duplication, UDP, Virtual Camera).
- `sunone_aimbot_2/detector/` - Inference backends (`trt_detector`, `dml_detector`), CUDA/D3D12 preprocessing (`cuda_preprocess.cu`, `dml_gpu_context`), C++ ONNX FP32->FP16 converter (`onnx_fp16_converter`), post-processing, `detection_buffer`.
- `sunone_aimbot_2/depth/` - Monocular depth estimation (`Depth Anything` on TensorRT) and depth masking.
- `sunone_aimbot_2/nodes/` - Typed node graph (`node_graph`) and frame runtime (`vision_runtime`).
- `sunone_aimbot_2/mcp/` & `tools/workflow_mcp.py` - Embedded MCP host (Windows Named Pipe) and Python stdio JSON-RPC bridge.
- `sunone_aimbot_2/web_server/` - Embedded HTTP server (port 5000), `web_ui.html`, and generated `embedded_html.h`.
- `sunone_aimbot_2/overlay/` & `sunone_aimbot_2/imgui/` - DirectX 11 ImGui overlay and node editor.
- `sunone_aimbot_2/mouse/` & `sunone_aimbot_2/include/aim_kalman.h` - Target tracking, 2D Kalman filter, and HID/serial output drivers.
- `tests/` - Runtime, node graph, overlay, and D3D12/DirectML zero-copy tests.

## Build & Verification
- First-time / full build (Ninja Multi-Config): `.\build_dml.bat` or `.\build_cuda.bat`
- Fast incremental rebuild: `.\build_no-options.bat -Backend DML` or `.\build_no-options.bat -Backend CUDA`
- Output binaries: `build\dml\Release\ai.exe` or `build\cuda\Release\ai.exe`
- Run full test suite: `ctest --test-dir build\dml -C Release --output-on-failure`
- Check live MCP bridge: `python tools/workflow_mcp.py --check`

## Engineering Rules
1. **Zero-copy hot path:** Keep frames in GPU memory (`GpuMat` or D3D11->D3D12 `DmlSharedSurface` + `IoBinding`) during capture/preprocess/inference; only copy to CPU when explicitly needed (preview, screenshot, dataset save).
2. **Thread safety:** Never mutate `NodeGraph` or `config` directly from background or MCP threads; apply editor/MCP updates inside `WorkflowMcp::process()` on the editor thread.
3. **Web UI sync:** When modifying `sunone_aimbot_2/web_server/web_ui.html`, regenerate `sunone_aimbot_2/web_server/embedded_html.h` via `tools/generate_embedded_html.py` so standalone `ai.exe` stays up to date.
4. **Paths:** Always resolve runtime assets (`models/`, `depth_models/`, configs) relative to the `ai.exe` directory, not `current_path()`.
5. **Tracking & GPU tests:** Run `input_runtime_tests` after changes to `AimbotTarget`, `aim_kalman.h`, or `mouse_thread_loop.cpp`, and `dml_gpu_context_tests` after changes to `dml_gpu_context`, `onnx_fp16_converter`, or `dml_detector`.
6. **Licensing:** Keep `LICENSE` and attribution in `README.md` intact.

## Commit Style
Use Conventional Commits prefixes for all commit messages:
- `fix:` — исправление ошибки/бага;
- `perf:` — оптимизация скорости;
- `refactor:` — переработка или чистка кода;
- `docs:` — обновление документации (`README.md` и т.п.);
- `test:` — добавление тестов;
- `chore:` — рутинные задачи по проекту (настройка сборки, `.gitignore`, удаление лишних файлов).
