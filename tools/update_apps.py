#!/usr/bin/env python3
"""Move every app that has a "repo" field to that repo's newest GitHub release.

Usage: python3 tools/update_apps.py [repo/apps.json]

"repo" is "owner/name". The zip can have any name. When a release holds more
than one, the one that installs into "folder" is used, and "file" can name it
if that is still not enough. Entries without "repo" are left as they are.
"""
import datetime, hashlib, io, json, os, re, sys, urllib.request, zipfile

LIMIT = 2048 * 1024 * 1024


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


def name_shape(name):
    """A zip name without its version number, so App-1.0.zip matches App-1.1.zip."""
    stem = name.lower().rsplit(".", 1)[0]
    return re.sub(r"[-_. ]*v?\d+(\.\d+)+([-_.]?(alpha|beta|rc)\.?\d*)?", "", stem)


def pick_zip(release, wanted, folder):
    """Find the app's zip in a release, whatever it is called this time."""
    zips = [a for a in release["assets"] if a["name"].lower().endswith(".zip")]
    if len(zips) == 1:
        return zips[0]
    if wanted:
        for match in (lambda n: n == wanted, lambda n: name_shape(n) == name_shape(wanted)):
            found = [a for a in zips if match(a["name"])]
            if len(found) == 1:
                return found[0]
    if folder:
        found = []
        for a in zips:
            try:
                check_zip(fetch(a["browser_download_url"]), folder)
                found.append(a)
            except (ValueError, zipfile.BadZipFile):
                pass
        if len(found) == 1:
            return found[0]
    raise ValueError("could not tell which zip to use")


def layout(names, folder):
    """Where the app sits in the zip, as (part to drop, part to put there).

    The same rules as find_layout in source/zipx.c.
    """
    low = [n.lower() for n in names]
    if any(n.startswith("apps/") for n in low):
        return "", ""
    want = folder.lower() + "/"
    boot = ("boot.dol", "boot.elf")
    dirs, wraps, bares = set(), set(), set()
    name = want[len("apps/"):]
    for n in low:
        first, slash, rest = n.partition("/")
        if not slash:
            if n in boot:
                dirs.add("")
        elif rest in boot:
            dirs.add(first + "/")
        elif rest.startswith(want) and rest[len(want):] in boot:
            wraps.add(first + "/")
        elif rest.startswith(name) and rest[len(name):] in boot:
            bares.add(first + "/")
    if len(wraps) == 1:
        return wraps.pop(), ""
    if not wraps and len(dirs) == 1:
        return dirs.pop(), folder + "/"
    if not wraps and not dirs and len(bares) == 1:
        return bares.pop(), "apps/"
    return "", ""


def check_zip(data, folder):
    """Refuse a release that would not install or has moved the app."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = z.namelist()
    for n in names:
        if n.startswith("/") or "\\" in n or ".." in n.split("/"):
            raise ValueError("unsafe file name in the zip")
    if folder:
        want = {(folder + "/boot." + ext).lower() for ext in ("dol", "elf")}
        drop, add = layout(names, folder)
        placed = {(add + n[len(drop):]).lower() for n in names if n.lower().startswith(drop)}
        if not want & placed:
            raise ValueError("no boot.dol or boot.elf in " + folder)


def update(app):
    release = latest_release(app["repo"])
    asset = pick_zip(release, app.get("file"), app.get("folder"))
    url = asset["browser_download_url"]
    if url == app.get("zip") and asset.get("digest") == "sha256:" + app.get("sha256", ""):
        return False
    data = fetch(url)
    digest = hashlib.sha256(data).hexdigest()
    if url == app.get("zip") and digest == app.get("sha256"):
        return False
    check_zip(data, app.get("folder"))
    tag = release["tag_name"].lstrip("vV")
    app.update(zip=url, sha256=digest, size=len(data),
               date=asset["updated_at"][:10])
    if re.search(r"\d", tag):    # a tag such as "latest" is not a version
        app["version"] = tag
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
