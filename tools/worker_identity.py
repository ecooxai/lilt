"""Attribute paired browser results to the worker the browser actually chooses."""
import hashlib
import subprocess


def selected(binary):
    query = subprocess.run([str(binary), "--js-worker"], capture_output=True,
                           text=True, timeout=5)
    worker = query.stdout.strip()
    if query.returncode == 2 and "Usage: lilt" in query.stderr:
        # Pre-selection revisions only had the QuickJS worker. A malformed
        # preference in a modern build must never take this legacy branch.
        worker = "lilt-js"
    elif query.returncode or worker not in ("lilt-js", "lilt-js-v8"):
        raise ValueError("The browser did not select an installed JS engine")
    path = binary.resolve().with_name(worker)
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Missing or invalid installed worker: {path}")
    return path


def checksums(binary, *fixtures):
    worker = selected(binary)
    def digest(path):
        with path.open("rb") as source:
            h = hashlib.sha256()
            for block in iter(lambda: source.read(1024 * 1024), b""):
                h.update(block)
        return h.hexdigest()
    # Retain the original key for consumers comparing older reports.
    values = {p.name: digest(p) for p in (binary, *fixtures)}
    values["lilt-js"] = digest(worker)
    return values
