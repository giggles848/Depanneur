#!/usr/bin/env python3
"""Move every app that has a "repo" field to that repo's newest GitHub release.

Usage: python3 tools/update_apps.py [repo/apps.json]

"repo" is "owner/name". "file" is the name of the zip in the release, and is
only needed when a release holds more than one zip. Entries without "repo"
are left as they are.
"""
import datetime, hashlib, io, json, os, re, sys, urllib.request, zipfile

LIMIT = 256 * 1024 * 1024


def fetch(url, token=None):
    req = urllib.request.Request(url, headers={"User-Agent": "Depanneur"})
    if token:
        req.add_header("Authorization", "Bearer " + token)
    with urllib.request.urlopen(req, timeout=60) as r:
        data = r.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise ValueError("download is too large")
    return data


def latest_release(repo):
    if not re.fullmatch(r"[A-Za-z0-9-]+/[A-Za-z0-9._-]+", repo):
        raise ValueError("repo should look like owner/name")
    url = "https://api.github.com/repos/%s/releases/latest" % repo
    return json.loads(fetch(url, os.environ.get("GITHUB_TOKEN")))


def pick_zip(release, wanted):
    zips = [a for a in release["assets"] if a["name"].lower().endswith(".zip")]
    if wanted:
        zips = [a for a in zips if a["name"] == wanted]
    if len(zips) != 1:
        raise ValueError("could not tell which zip to use")
    return zips[0]


def check_zip(data, folder):
    """Refuse a release that would not install or has moved the app."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = z.namelist()
    for n in names:
        if n.startswith("/") or "\\" in n or ".." in n.split("/"):
            raise ValueError("unsafe file name in the zip")
    if folder:
        want = {(folder + "/boot." + ext).lower() for ext in ("dol", "elf")}
        if not want & {n.lower() for n in names}:
            raise ValueError("no boot.dol or boot.elf in " + folder)


def update(app):
    release = latest_release(app["repo"])
    asset = pick_zip(release, app.get("file"))
    url = asset["browser_download_url"]
    if url == app.get("zip") and asset.get("digest") == "sha256:" + app.get("sha256", ""):
        return False
    data = fetch(url)
    digest = hashlib.sha256(data).hexdigest()
    if url == app.get("zip") and digest == app.get("sha256"):
        return False
    check_zip(data, app.get("folder"))
    app.update(zip=url, sha256=digest, size=len(data),
               version=release["tag_name"].lstrip("vV"),
               date=asset["updated_at"][:10])
    return True


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "repo/apps.json"
    with open(path, encoding="utf-8") as f:
        catalog = json.load(f)
    changed = []
    for app in catalog["apps"]:
        if not app.get("repo"):
            continue
        try:
            if update(app):
                changed.append("%s %s" % (app["id"], app["version"]))
        except Exception as e:  # one broken release must not stop the rest
            print("::warning::%s: %s" % (app.get("id"), e))
    if changed:
        catalog["updated"] = datetime.date.today().isoformat()
        with open(path, "w", encoding="utf-8") as f:
            json.dump(catalog, f, indent=2, ensure_ascii=False)
            f.write("\n")
    print("Updated: " + (", ".join(changed) or "nothing"))


if __name__ == "__main__":
    main()
