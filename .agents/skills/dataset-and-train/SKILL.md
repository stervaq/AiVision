---
name: dataset-and-train
description: Build balanced YOLO detection datasets, train models, evaluate per-class confusion/false-positives, and deploy ONNX models to AiVision. Use when preparing datasets, training YOLO, or validating model accuracy.
---

# Dataset & YOLO Training Workflow

## 1. Dataset Integrity Rules
- Always verify every image path matches its label file (`glob(stem + ".*")` — never rename `.txt` to `.jpg`/`.png`).
- Include clean negative frames (frames with `0` objects and empty `.txt` labels) to suppress false positives on maps/props.
- Check `data.yaml` split keys (`train:`, `val:`) and exact class IDs (for CS2 teams model: `0: ct_head`, `1: t_head`).

## 2. Export & DirectML Compatibility
- Export ONNX at fixed input size (`imgsz=320`, `opset=17`, `simplify=True`).
- Standard `FP32` `.onnx` exports work out of the box: `DirectMLDetector` automatically converts and caches `<model>.onnx.dml_fp16` on first load via `OnnxFp16Converter` (and converts `embedded_model.bin` in memory).
- Never claim accuracy without running quantitative validation on `val` + hard-negative / clean-negative sets (per-class precision/recall and cross-class confusion).
