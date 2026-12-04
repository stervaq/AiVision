# AiVision2

Low-latency real-time Computer Vision, Depth Estimation, and AI-workflow engine built with C++17, CUDA/TensorRT, DirectML, and Model Context Protocol (MCP) support.

## Key Features

- **Dual GPU Inference Backends**
  - **CUDA + TensorRT:** High-throughput inference with custom CUDA preprocessing (`cuda_preprocess.cu`), TensorRT engine generation/execution, and optional cuDNN support.
  - **DirectML + ONNX Runtime:** Hardware-accelerated `.onnx` inference across Windows GPUs without requiring an NVIDIA CUDA stack.
- **Monocular Depth Estimation**
  - Integrated `Depth Anything` on TensorRT (`depth_anything_trt`) for real-time depth map inference and spatial masking (`depth_mask`).
- **Low-Latency Video Capture**
  - Multiple capture backends: Windows.Graphics.Capture (`WinRT`), DXGI `Desktop Duplication API`, `UDP` stream capture, and `Virtual Camera` input.
- **Node-Based Vision Pipeline**
  - Configurable node graph (`nodes/node_graph`, `vision_runtime`) for chaining capture, detection, depth, and output stages.
- **Real-Time UI & Embedded Web Server**
  - Desktop `ImGui` overlay for live inspection and configuration.
  - Built-in C++ `web_server` serving an embedded HTML/JS Web UI (`sunone_aimbot_2/web_server`).
- **MCP (Model Context Protocol) Integration**
  - Built-in MCP workflow host (`sunone_aimbot_2/mcp`) and Python MCP bridge (`tools/workflow_mcp.py`) allowing LLM agents to inspect application state and configure vision workflows over JSON-RPC.

## Project Structure

```text
AiVision2/
├── sunone_aimbot_2/
│   ├── capture/          # WinRT, DXGI Desktop Duplication, UDP, Virtual Camera capture
│   ├── detector/         # TensorRT & DirectML detectors, CUDA preprocessing, post-processing
│   ├── depth/            # Depth Anything (TensorRT) & depth mask utilities
│   ├── nodes/            # Node graph, vision runtime, preview & config bridge
│   ├── mcp/              # Embedded MCP workflow host & application control
│   ├── web_server/       # Embedded HTTP server & Web UI
│   ├── overlay/          # ImGui overlay & rendering
│   ├── benchmarks/       # Inference & pipeline benchmarks
│   └── tensorrt/         # TensorRT runtime helpers
├── tools/                # Build scripts (CUDA/DML/OpenCV), Web UI generator, workflow_mcp.py
├── docs/                 # Build, configuration, and usage guides
├── tests/                # Test suite
└── CMakeLists.txt        # CMake + Ninja build configuration
```

## Quick Build (Windows 10/11 x64)

### Prerequisites
- Visual Studio or Visual Studio Build Tools (Desktop development with C++)
- Windows SDK (with C++/WinRT headers)
- CMake & PowerShell
- For **CUDA + TensorRT** backend: NVIDIA GPU (Turing/RTX or newer), CUDA Toolkit 13.1+, TensorRT 10, OpenCV 4.13.0 with CUDA
- For **DML** backend: Any DirectML-capable GPU (dependencies and DML OpenCV are configured automatically by the wrapper scripts)

### Build Commands

Run the interactive builder from the repository root:

```powershell
.\BUILDER.bat
```

Or invoke a specific backend directly:

```powershell
# DirectML + ONNX Runtime
.\build_dml.bat

# CUDA + TensorRT
.\build_cuda.bat
```

For fast local rebuilds after initial configuration:

```powershell
.\build_no-options.bat -Backend DML
.\build_no-options.bat -Backend CUDA
```

Compiled binaries are placed in `build\dml\Release\ai.exe` or `build\cuda\Release\ai.exe`. Place detector `.onnx`/`.engine` files in `models/` and depth models in `depth_models/` next to `ai.exe`.

For detailed dependency layout and CMake options, see [docs/build.md](docs/build.md).

## MCP Server Usage

`tools/workflow_mcp.py` exposes the running application to MCP-compatible AI clients over stdio JSON-RPC.

Verify connection to a running instance:

```powershell
python tools/workflow_mcp.py --check
```

## Documentation

- [Build Guide](docs/build.md)
- [Configuration](docs/config.md)
- [Guides](docs/guides.md)
