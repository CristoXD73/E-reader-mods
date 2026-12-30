"""Sends the iPhone app to GitHub, where a Mac builds it, and waits for the answer.
    python iphone.py "What changed"     commit, push and wait
    python iphone.py                    only look at the newest build
"""
import json, pathlib, re, subprocess, sys, time, urllib.request

REPO = pathlib.Path(__file__).resolve().parents[3]
API = "https://api.github.com/repos/CristoXD73/E-reader-mods"
SECRET = re.compile(r"\.(p8|p12|pem|key|cer|mobileprovision|ipa)$|link\.key$|private\.key$", re.I)


def git(*args, check=True):
    done = subprocess.run(["git", "-c", "user.name=CristoXD73", "-c", "user.email=CristoXD73@users.noreply.github.com", "-c", "credential.https://github.com.helper=",
                           "-c", "credential.https://github.com.helper=manager", "-C", str(REPO), *args], capture_output=True, text=True, encoding="utf8")
    if check and done.returncode: sys.exit(done.stderr or done.stdout)
    return done.stdout.strip()


def ask(path):
    with urllib.request.urlopen(urllib.request.Request(API + path, headers={"User-Agent": "iphone.py", "Accept": "application/vnd.github+json"}), timeout=20) as r: return json.load(r)


def newest(sha=None):
    runs = ask("/actions/workflows/iphone-app.yml/runs?per_page=5" + (f"&event=push&head_sha={sha}" if sha else ""))["workflow_runs"]
    return runs[0] if runs else None


def tell(run):
    print(f"{run['conclusion'] or run['status']}: {run['display_title']}  {run['html_url']}")
    if run["conclusion"] in (None, "success"): return run["conclusion"] == "success"
    for job in ask(f"/actions/runs/{run['id']}/jobs")["jobs"]:
        for step in job.get("steps", []):
            if step["conclusion"] == "failure": print("  went wrong at:", step["name"])
        for note in ask(f"/check-runs/{job['id']}/annotations"):
            if note["annotation_level"] == "failure": print("  ", note["message"][:300])
    return False


def main():
    if len(sys.argv) < 2:
        run = newest(); return tell(run) if run else print("Nothing was built yet.")
    git("add", "-f", ".github/workflows/iphone-app.yml"); git("add", "xteink/iphone-app")
    staged = git("diff", "--cached", "--name-only").splitlines()
    bad = [s for s in staged if SECRET.search(s)]
    if bad: git("reset", "-q"); sys.exit("Stopped, these must not go to GitHub: " + ", ".join(bad))
    if not staged: sys.exit("Nothing has changed.")
    git("commit", "-m", sys.argv[1]); git("push", "-q", "origin", "HEAD:main"); sha = git("rev-parse", "HEAD"); print("Sent", sha[:7], "- a Mac at GitHub builds it now.", flush=True)
    end = time.time() + 35 * 60
    while time.time() < end:
        time.sleep(75)  # without signing in GitHub answers 60 times an hour
        try: run = newest(sha)
        except OSError: continue
        if run and run["status"] == "completed": return tell(run)
    print("It takes long. Look again later with: python iphone.py")


if __name__ == "__main__": sys.exit(0 if main() is not False else 1)
