"""Launch or collect a native build without changing the local checkout."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess as sp
import sys
import tempfile
import time
from zipfile import BadZipFile, ZipFile, is_zipfile
import xml.etree.ElementTree as ET

platforms = ("windows", "linux", "macos")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("platform", choices=(*platforms, "all"))
parser.add_argument("--run-id", type=int, help="Collect an existing run without pushing a branch")
parser.add_argument("--output", type=Path, default=Path("build/native-results"))
parser.add_argument("--logs-only", action="store_true", help="Do not download SDK artifacts")
args = parser.parse_args()
args.output = args.output.resolve()
os.chdir(Path(__file__).resolve().parents[1])


def command(*cmd):
    return sp.check_output(cmd, text=True).strip()


def api(endpoint):
    for attempt in range(3):
        try:
            return json.loads(command("gh", "api", f"repos/{repo}/actions/{endpoint}"))
        except (sp.CalledProcessError, json.JSONDecodeError):
            if attempt == 2:
                raise
            time.sleep(5 * (attempt + 1))


def launch():
    sha = command("git", "rev-parse", "HEAD")
    if command("git", "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=dirty"):
        sys.exit("Commit tracked changes first. Only committed files are sent to GitHub.")
    if command("git", "remote", "get-url", "--push", "origin") != command("git", "remote", "get-url", "origin"):
        sys.exit("origin has different fetch and push URLs; refusing to publish.")
    branch = f"codex/verify-{args.platform}/{sha[:10]}-{secrets.token_hex(5)}"
    ref = f"refs/heads/{branch}"
    print(f"Pushing committed {sha} to {repo} as {branch}", flush=True)
    sp.run(["git", "push", "origin", f"{sha}:{ref}"], check=True)
    try:
        for _ in range(36):
            runs = api(f"runs?branch={branch}&head_sha={sha}&event=push")["workflow_runs"]
            for run in runs:
                if run["path"] == ".github/workflows/mysql-native.yml":
                    return run["id"], ref, sha
            time.sleep(5)
        raise TimeoutError(f"No workflow run found. Check GitHub Actions and branch {branch}.")
    except BaseException:
        print(f"Branch retained for diagnosis: {branch}", file=sys.stderr)
        raise


def download(run_id, name, dest):
    """Fetch a verified archive in ranges so slow connections can resume."""
    artifacts = api(f"runs/{run_id}/artifacts")["artifacts"]
    artifact = next((a for a in artifacts if a["name"] == name and not a["expired"]), None)
    if not artifact or not (artifact.get("digest") or "").startswith("sha256:"):
        raise ValueError(f"Missing artifact or SHA-256 for {name}")
    size = artifact["size_in_bytes"]
    parts = dest / f".parts-{artifact['id']}"
    parts.mkdir(exist_ok=True)
    url = f"repos/{repo}/actions/artifacts/{artifact['id']}/zip"
    chunk = 512 * 1024

    def fetch(start):
        path = parts / str(start)
        end = min(size, start + chunk)
        if path.exists() and path.stat().st_size == end - start:
            return path
        for attempt in range(3):
            try:
                data = sp.check_output(["gh", "api", url, "-H", f"Range: bytes={start}-{end-1}"],
                                       timeout=120)
                if len(data) != end - start:
                    raise ValueError("Incomplete range response")
                path.write_bytes(data)
                return path
            except (sp.SubprocessError, ValueError):
                if attempt == 2:
                    raise
                time.sleep(3)

    print(f"Downloading {name} ({size / 1048576:.1f} MiB)", flush=True)
    digest = hashlib.sha256()
    with tempfile.TemporaryFile() as archive, ThreadPoolExecutor(8) as pool:
        for part in pool.map(fetch, range(0, size, chunk)):
            data = part.read_bytes()
            digest.update(data)
            archive.write(data)
        shutil.rmtree(parts)
        if "sha256:" + digest.hexdigest() != artifact["digest"]:
            raise ValueError(f"SHA-256 mismatch for {name}")
        with ZipFile(archive) as z:
            for member in z.namelist():
                if member == "native.log" or (Path(member).parent == Path("results")
                                               and member.endswith((".xml", ".zip"))):
                    z.extract(member, dest)


def collect(run_id):
    run = api(f"runs/{run_id}")
    if run["path"] != ".github/workflows/mysql-native.yml":
        sys.exit("Unexpected workflow. Only mysql-native.yml is supported.")
    print(run["html_url"], run["head_sha"], flush=True)
    folder = args.output / str(run_id) / str(run["run_attempt"])
    folder.mkdir(parents=True, exist_ok=True)
    names = platforms if args.platform == "all" else (args.platform,)
    last = None
    while True:
        jobs = {j["name"]: j for j in api(f"runs/{run_id}/jobs")["jobs"]}
        state = {name: jobs[name]["conclusion"] or jobs[name]["status"] for name in names if name in jobs}
        if state != last:
            print(state, flush=True)
            last = state
        if all(name in jobs and jobs[name]["status"] == "completed" for name in names):
            break
        if api(f"runs/{run_id}")["status"] == "completed":
            # Refresh once to catch the final job transition.
            jobs = {j["name"]: j for j in api(f"runs/{run_id}/jobs")["jobs"]}
            break
        time.sleep(25)
    summary = {"url": run["html_url"], "sha": run["head_sha"], "checks": {}}
    for name in names:
        job = jobs.get(name, {})
        status = job.get("conclusion") or "missing"
        if status == "success" and not any(
                s["name"] == "Build Release and verify installed SDK" and s["conclusion"] == "success"
                for s in job["steps"]):
            status = "skipped"
        dest = folder / name
        dest.mkdir(exist_ok=True)
        if job and status != "skipped":
            with (dest / "job.log").open("wb") as log:
                rc = sp.call(["gh", "api", f"repos/{repo}/actions/jobs/{job['id']}/logs"], stdout=log)
            if rc and status == "success":
                status = "log download failed"
            if not args.logs_only:
                try:
                    download(run_id, f"mysql-{name}-{job['run_attempt']}", dest)
                except (OSError, sp.SubprocessError, ValueError, BadZipFile) as error:
                    print(error, file=sys.stderr)
                    if status == "success":
                        status = "SDK download failed"
                if status == "success":
                    tests = ["static"] if name != "windows" else ["static", "shared", "static-query", "shared-query"]
                    # upload-artifact preserves the results/ directory alongside native.log.
                    files = dest / "results" if (dest / "results").is_dir() else dest
                    if not is_zipfile(files / "sdk.zip"):
                        status = "SDK download failed"
                    else:
                        for test in tests:
                            xml = files / f"{test}.xml"
                            expected = "query" if test.endswith("-query") else "clientVersion"
                            cases = ET.parse(xml).findall(".//testcase") if xml.exists() else []
                            if not any(case.get("name") == expected and case.get("status") == "run"
                                       and case.get("result") == "completed" and case.find("failure") is None
                                       for case in cases):
                                status = f"missing or failed test: {test}"
        summary["checks"][name] = status
        print(f"{name}: {status} ({dest})", flush=True)
    (folder / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    return all(s == "success" for s in summary["checks"].values())


if __name__ == "__main__":
    url = command("git", "remote", "get-url", "origin")
    if not url.startswith(("git@github.com:", "https://github.com/")):
        sys.exit("A github.com origin is required.")
    repo = url.split("github.com", 1)[1].lstrip(":/").removesuffix(".git")
    if args.run_id:
        sys.exit(0 if collect(args.run_id) else 1)
    run_id, ref, sha = launch()
    try:
        passed = collect(run_id)
    finally:
        # Only delete our unique scratch ref if it still points to the original commit.
        sp.run(["git", "push", f"--force-with-lease={ref}:{sha}", "origin", f":{ref}"], check=True)
    sys.exit(0 if passed else 1)
