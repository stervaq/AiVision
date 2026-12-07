---
name: package-release
description: Sync embedded Web UI, rebuild Release binary, and package a clean portable AiVision distribution (without license.key, personal paths, or COM port bindings). Use when preparing a new release build or zip archive.
---

# Release Packaging Workflow

## 1. Sync Embedded Web UI
If `sunone_aimbot_2/web_server/web_ui.html` was modified, regenerate `sunone_aimbot_2/web_server/embedded_html.h` before compiling:
```powershell
python "C:\sunone_aimbot_2\tools\generate_embedded_html.py"
```

## 2. Rebuild & Verify
Run `build-and-test` (`cmake --build build\dml --config Release` and `ctest --test-dir build\dml -C Release --output-on-failure`).

## 3. Clean Portable Distribution Checklist
When assembling `dist\AiVision_CS2` and `dist\AiVision_CS2.zip`:
1. Include `AiVision.exe` (copied from `build\dml\Release\ai.exe`), required runtime `.dll` files (`DirectML.dll`, `onnxruntime*.dll`, `opencv_world*.dll`), `web_ui.html`, `start.bat`, `settings.bat`.
2. Create empty `models/`, `depth_models/`, `profiles/`, `screenshots/` folders (runtime resolves paths relative to `AiVision.exe`).
3. **Never** include `license.key`, `.dml_fp16` cache files, or personal screenshots.
4. Sanitize `config.ini` and `node_graphs.ini`:
   - `input_method = WIN32`, `makcu_port = COM0`, `makcu_enable_keys = false`
   - `local_mcp_enabled = false`
   - `collect_output_dir = screenshots` (no absolute user paths)
   - `capture_window_title = Counter-Strike 2`
