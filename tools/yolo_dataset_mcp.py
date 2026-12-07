"""MCP server for inspecting YOLO datasets (images + .txt labels)."""

from collections import Counter
from pathlib import Path
from mcp.server.fastmcp import FastMCP

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp", ".webp"}

mcp = FastMCP("YoloDatasetInspector")


def _resolve_dirs(dataset_dir: str) -> tuple[Path, Path]:
    root = Path(dataset_dir)
    images_dir = root / "images"
    labels_dir = root / "labels"
    if images_dir.is_dir() and labels_dir.is_dir():
        return images_dir, labels_dir
    return root, root


def _collect_files(images_dir: Path, labels_dir: Path) -> tuple[dict[str, Path], dict[str, Path]]:
    images = {
        p.stem: p
        for p in images_dir.rglob("*")
        if p.is_file() and p.suffix.lower() in IMAGE_EXTS
    }
    labels = {
        p.stem: p
        for p in labels_dir.rglob("*.txt")
        if p.is_file() and p.name.lower() != "classes.txt"
    }
    return images, labels


@mcp.tool()
def dataset_stats(dataset_dir: str) -> dict:
    """Count images, label files, empty labels, and class distribution in a YOLO dataset."""
    root = Path(dataset_dir)
    if not root.exists():
        return {"error": f"Directory not found: {dataset_dir}"}

    images_dir, labels_dir = _resolve_dirs(dataset_dir)
    images, labels = _collect_files(images_dir, labels_dir)

    class_counts: Counter[int] = Counter()
    empty_labels = 0
    total_boxes = 0

    for label_path in labels.values():
        lines = [line.strip() for line in label_path.read_text(encoding="utf-8", errors="ignore").splitlines() if line.strip()]
        if not lines:
            empty_labels += 1
            continue
        for line in lines:
            parts = line.split()
            if parts and parts[0].lstrip("-").isdigit():
                class_counts[int(parts[0])] += 1
                total_boxes += 1

    return {
        "dataset_dir": str(root),
        "images_count": len(images),
        "labels_count": len(labels),
        "empty_labels": empty_labels,
        "total_boxes": total_boxes,
        "class_distribution": {str(k): v for k, v in sorted(class_counts.items())},
    }


@mcp.tool()
def find_broken_labels(dataset_dir: str, max_issues: int = 50) -> dict:
    """Find malformed YOLO label lines (wrong column count or coordinates outside [0, 1])."""
    root = Path(dataset_dir)
    if not root.exists():
        return {"error": f"Directory not found: {dataset_dir}"}

    images_dir, labels_dir = _resolve_dirs(dataset_dir)
    _, labels = _collect_files(images_dir, labels_dir)

    issues = []
    for label_path in labels.values():
        lines = label_path.read_text(encoding="utf-8", errors="ignore").splitlines()
        for line_num, raw in enumerate(lines, start=1):
            stripped = raw.strip()
            if not stripped:
                continue
            parts = stripped.split()
            if len(parts) != 5:
                issues.append({"file": str(label_path), "line": line_num, "reason": f"Expected 5 values, got {len(parts)}"})
                continue
            try:
                cls_id = int(parts[0])
                coords = [float(x) for x in parts[1:]]
            except ValueError:
                issues.append({"file": str(label_path), "line": line_num, "reason": "Non-numeric values"})
                continue
            if cls_id < 0 or any(c < 0.0 or c > 1.0 for c in coords):
                issues.append({"file": str(label_path), "line": line_num, "reason": "Class < 0 or coords out of [0, 1]"})
            if len(issues) >= max_issues:
                return {"issues_found": len(issues), "truncated": True, "issues": issues}

    return {"issues_found": len(issues), "truncated": False, "issues": issues}


@mcp.tool()
def find_unpaired_files(dataset_dir: str, max_items: int = 50) -> dict:
    """Find images without matching .txt labels and labels without matching images."""
    root = Path(dataset_dir)
    if not root.exists():
        return {"error": f"Directory not found: {dataset_dir}"}

    images_dir, labels_dir = _resolve_dirs(dataset_dir)
    images, labels = _collect_files(images_dir, labels_dir)

    images_without_labels = [str(images[k]) for k in sorted(images.keys() - labels.keys())[:max_items]]
    labels_without_images = [str(labels[k]) for k in sorted(labels.keys() - images.keys())[:max_items]]

    return {
        "images_without_labels_count": len(images.keys() - labels.keys()),
        "labels_without_images_count": len(labels.keys() - images.keys()),
        "images_without_labels_sample": images_without_labels,
        "labels_without_images_sample": labels_without_images,
    }


if __name__ == "__main__":
    mcp.run(transport="stdio")
