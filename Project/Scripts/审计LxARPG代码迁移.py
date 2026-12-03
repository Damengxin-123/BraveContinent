"""核对本次纯代码迁移的源文件、适配差异与 Content 完整性，不改写业务资产。"""
from pathlib import Path
from collections import Counter
import hashlib
import json

project = Path(__file__).resolve().parent.parent
manifest_path = project / "迁移" / "LxARPG源码迁移清单.json"
manifest = json.loads(manifest_path.read_text(encoding="utf-8"))


def digest(path):
    """计算完整文件内容的 SHA256。"""
    return hashlib.sha256(path.read_bytes()).hexdigest()


adapted = []
source_changes = []
for entry in manifest["files"]:
    module_root = (project / "Source" / entry["module"]).resolve()
    destination = (module_root / entry["path"]).resolve()
    assert destination.is_relative_to(module_root), "清单目标路径越界"
    assert destination.suffix in (".h", ".cpp", ".inl", ".hpp"), "清单含非源码文件"
    entry["destinationSha256"] = digest(destination)
    entry["adapted"] = entry["destinationSha256"] != entry["sourceSha256"]
    if entry["adapted"]:
        adapted.append(entry["module"] + "/" + entry["path"])
    if digest(Path(entry["source"])) != entry["sourceSha256"]:
        source_changes.append(entry["source"])

before = json.loads((project / "Saved" / "MigrationTools" / "content_before.json").read_text(encoding="utf-8"))
after = {path.relative_to(project / "Content").as_posix(): digest(path)
         for path in (project / "Content").rglob("*") if path.is_file()}
added = sorted(set(after) - set(before))
removed = sorted(set(before) - set(after))
changed = sorted(path for path in set(before) & set(after) if before[path] != after[path])
report = {
    "mode": "code-only",
    "source_file_count": len(manifest["files"]),
    "source_files_by_module": dict(Counter(entry["module"] for entry in manifest["files"])),
    "ui_source_file_count": sum(entry["path"].startswith("LxSource/UI/") for entry in manifest["files"]),
    "adapted_source_files": adapted,
    "source_project_files_changed_since_copy": source_changes,
    "content_before_count": len(before),
    "content_after_count": len(after),
    "content_added": added,
    "content_removed": removed,
    "content_changed": changed,
    "content_unchanged": not (added or removed or changed),
    "source_config_copied": False,
    "source_content_copied": False,
}
manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
(project / "迁移" / "LxARPG迁移审计.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
print(json.dumps(report, ensure_ascii=True, indent=2))
assert report["content_unchanged"], "现有 Content 与本次迁移前快照不同，需要核对"
assert not source_changes, "来源工程在复制后发生变化，请核对源版本"
