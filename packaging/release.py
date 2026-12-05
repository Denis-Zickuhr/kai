#!/usr/bin/env python3
"""Publica uma release do Kai à mão. É um programa KIP: rode pelo comando "Publish release" do kai.yml.

Builda o commit de origin/<branch> (nunca o checkout local) num worktree próprio, via docker compose, assina o
SHA256SUMS e só então mexe no GitHub: com "sobrescrever", a release antiga só é apagada depois do build pronto.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

import kip

# Pela raiz do repositório no diretório atual, e não por __file__: colado dentro do comando, o script não tem arquivo.
ROOT = Path(subprocess.run(["git", "rev-parse", "--show-toplevel"], capture_output=True, text=True).stdout.strip()
            or ".").resolve()
WORK = Path.home() / ".cache" / "kai-release"
# Projeto compose próprio: os volumes de build da release não se misturam com os do dia a dia.
COMPOSE_PROJECT = "kai-release"
BUILD_VOLUMES = {"linux": "kai-linux-build", "windows": "kai-win-build"}
TAG_RE = re.compile(r"^v(\d+\.\d+\.\d+)(?:-(beta\.\d+))?$")
DEFAULT_KEY = str(Path.home() / "kai-update-signing-key.pem")


class Failure(Exception):
    pass


def run(*args, cwd=ROOT, env=None, check=True):
    """Comando curto: devolve o CompletedProcess com a saída capturada."""
    result = subprocess.run(args, cwd=cwd, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if check and result.returncode != 0:
        raise Failure(f"`{' '.join(args)}` failed: {(result.stderr or result.stdout).strip()[-1500:]}")
    return result


def stream(*args, cwd, env=None):
    """Comando longo: a saída vai para o stderr (Details > Log). O stdout é o canal do protocolo."""
    kip.log("$ " + " ".join(args))
    code = subprocess.run(args, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=sys.stderr).returncode
    if code != 0:
        raise Failure(f"`{' '.join(args)}` exited with {code}. See Details > Log.")


def show(ref, path):
    return run("git", "show", f"{ref}:{path}").stdout


def tree_info(branch):
    """O que está em origin/<branch>, ou None se o branch não existe."""
    ref = f"origin/{branch}"
    sha = run("git", "rev-parse", "--verify", "-q", ref, check=False).stdout.strip()
    if not sha:
        return None
    cmake = show(ref, "CMakeLists.txt")
    core = re.search(r"project\(kai VERSION (\d+\.\d+\.\d+)", cmake)
    pre = re.search(r'set\(KAI_VERSION_PRERELEASE "([^"]*)"', cmake)
    workflows = run("git", "ls-tree", "--name-only", ref, ".github/workflows/").stdout.split()
    return {
        "branch": branch,
        "sha": sha,
        "core": core.group(1) if core else "?",
        "pre": pre.group(1) if pre else "",
        "subject": run("git", "log", "-1", "--format=%s", sha).stdout.strip(),
        "release_workflows": [w for w in workflows if "release" in w],
    }


def existing_release(tag):
    """(tag remota existe, release existe, notas atuais, nomes dos assets)."""
    has_tag = bool(run("git", "ls-remote", "--tags", "origin", f"refs/tags/{tag}").stdout.strip())
    view = run("gh", "release", "view", tag, "--json", "body", "-q", ".body", check=False)
    if view.returncode != 0:
        if "release not found" not in view.stderr:
            raise Failure(f"Could not ask GitHub about {tag}: {view.stderr.strip()}")
        return has_tag, False, "", []
    assets = run("gh", "release", "view", tag, "--json", "assets", "-q", ".assets[].name").stdout.split()
    return has_tag, True, view.stdout.strip(), assets


def check_inputs(values, trees):
    """Erros por campo do formulário ({} = tudo certo)."""
    errors = {}
    tag = values.get("tag", "").strip()
    match = TAG_RE.match(tag)
    tree = trees[values["branch"]]
    platforms = values.get("platforms") or {}
    if not match:
        errors["tag"] = "Use vX.Y.Z or vX.Y.Z-beta.N"
    elif match.group(1) != tree["core"]:
        errors["tag"] = f"CMakeLists.txt of {tree['branch']} is {tree['core']}"
    elif not match.group(2) and tree["pre"]:
        errors["tag"] = f"Stable tag, but {tree['branch']} is still {tree['pre']}"
    elif not (values.get("opts") or {}).get("force"):
        has_tag, has_release, _, _ = existing_release(tag)
        if has_tag or has_release:
            errors["tag"] = "Already published. Turn on Overwrite to replace it"
    if tree["release_workflows"]:
        errors["branch"] = "Still has release workflows: merge their removal first"
    if not any(platforms.values()):
        errors["platforms"] = "Pick at least one"
    key = Path(values.get("key", "")).expanduser()
    if not key.is_file():
        errors["key"] = "File not found"
    else:
        try:
            sign(key, None)
        except Failure as error:
            errors["key"] = str(error)[-200:]
    return errors


def sign(key, checksums):
    """Assina `checksums`; com None, só confere que a chave é a que o Kai conhece."""
    env = dict(os.environ, UPDATE_SIGNING_KEY=Path(key).read_text())
    script = str(ROOT / "packaging" / "sign-checksums.sh")
    if checksums:
        run("bash", script, str(checksums), env=env)
        return
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / "probe"
        probe.write_text("probe\n")
        run("bash", script, str(probe), env=env)


def default_notes(tag, sha):
    previous = run("git", "describe", "--tags", "--abbrev=0", "--match", "v*", "--exclude", tag, sha,
                   check=False).stdout.strip()
    if not previous:
        return ""
    subjects = run("git", "log", "--no-merges", "--format=- %s", f"{previous}..{sha}").stdout.strip()
    return f"## Changes since {previous}\n\n{subjects}"


def compose(tree, *args, env):
    stream("docker", "compose", "-p", COMPOSE_PROJECT, *args, cwd=tree, env=env)


def build(platform, tree, pre):
    env = dict(os.environ, KAI_VERSION_PRERELEASE=pre, KAI_BUILD_INSTALLER="1", KAI_CLEAN_BUILD="0")
    # Volume de build novo a cada release: o CMakeCache guardaria o pré-release da anterior.
    run("docker", "volume", "rm", "-f", f"{COMPOSE_PROJECT}_{BUILD_VOLUMES[platform]}")
    compose(tree, "build", f"build-{platform}", env=env)
    compose(tree, "run", "--rm", "-T", f"build-{platform}", env=env)


def collect(platform, dist, out, version):
    if platform == "linux":
        appimage = dist / "Kai-x86_64.AppImage"
        if not appimage.is_file():
            raise Failure("No AppImage was produced (linuxdeploy failed?). See Details > Log.")
        shutil.copy2(appimage, out / f"kai-{version}-linux-x86_64.AppImage")
        return
    setup, portable = dist / "kai-setup.exe", dist / "kai-windows"
    if not setup.is_file() or not (portable / "kai.exe").is_file():
        raise Failure("The Windows build did not produce the installer and the portable folder.")
    shutil.copy2(setup, out / f"kai-{version}-setup.exe")
    with zipfile.ZipFile(out / f"kai-{version}-windows-x86_64.zip", "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(portable.rglob("*")):
            if path.is_file():
                archive.write(path, path.relative_to(portable))


def remove_tree(tree):
    if not tree.exists():
        return
    # Os containers escrevem em dist/ com outro usuário: quem apaga é um container também.
    if (tree / "dist").is_dir():
        for image in ("kai-build-linux", "kai-build-windows"):
            done = run("docker", "run", "--rm", "--user", "0", "-v", f"{tree / 'dist'}:/w", "--entrypoint", "sh",
                       image, "-c", "rm -rf /w/* /w/.[!.]*", check=False)
            if done.returncode == 0:
                break
    run("git", "worktree", "remove", "--force", str(tree), check=False)
    shutil.rmtree(tree, ignore_errors=True)
    run("git", "worktree", "prune", check=False)


def publish(tag, sha, out, notes, prerelease, force):
    has_tag, has_release, _, _ = existing_release(tag)  # de novo: o build demora
    if (has_tag or has_release) and not force:
        raise Failure(f"{tag} was published while building. Nothing was changed.")
    if has_release:
        run("gh", "release", "delete", tag, "--yes")
    run("git", "tag", "--force", tag, sha)
    run("git", "push", *(["--force"] if has_tag else []), "origin", f"refs/tags/{tag}")
    notes_file = out.parent / "notes.md"
    notes_file.write_text(notes + "\n")
    assets = [str(p) for p in sorted(out.iterdir())]
    args = ["gh", "release", "create", tag, *assets, "--verify-tag", "--title", f"Kai {tag[1:]}",
            "--notes-file", str(notes_file)]
    if prerelease:
        args.append("--prerelease")
    return run(*args).stdout.strip()


def ask():
    for tool in ("git", "gh", "docker", "openssl", "bash"):
        if not shutil.which(tool):
            raise Failure(f"`{tool}` is not installed.")
    run("gh", "auth", "status")
    run("docker", "info")
    kip.progress(None, "Fetching origin…")
    run("git", "fetch", "--prune", "origin")
    trees = {name: info for name in ("main", "beta") if (info := tree_info(name))}
    if not trees:
        raise Failure("Neither origin/main nor origin/beta exists.")

    first = next(iter(trees.values()))
    suggestion = f"v{first['core']}" + (f"-{first['pre']}" if first["pre"] else "")
    values = kip.prompt(
        [
            {"name": "branch", "type": "select", "label": "Tree", "style": "cards", "required": True,
             "default": first["branch"], "remember": False,
             "options": [{"value": t["branch"], "label": t["branch"],
                          "description": f"{t['sha'][:7]} · {t['core']} {t['pre']} · {t['subject']}"}
                         for t in trees.values()]},
            {"name": "tag", "type": "text", "label": "Tag", "required": True, "default": suggestion,
             "remember": False},
            {"name": "platforms", "type": "flags", "label": "Assets",
             "options": [{"name": "linux", "label": "Linux (AppImage)", "default": True},
                         {"name": "windows", "label": "Windows (setup + zip)", "default": True}]},
            {"name": "opts", "type": "flags", "label": "Release", "remember": False,
             "options": [{"name": "force", "label": "Overwrite if it exists", "default": False}]},
            {"name": "key", "type": "text", "label": "Signing key (PEM)", "required": True, "default": DEFAULT_KEY},
        ],
        id="release", title="New release", submit_label="Next",
        validate=lambda v: check_inputs(v, trees),
    )
    return values, trees[values["branch"]]


def main():
    kip.hello(title="Kai release")
    values, tree_data = ask()
    tag = values["tag"].strip()
    version, sha = tag[1:], tree_data["sha"]
    pre = TAG_RE.match(tag).group(2) or ""
    force = bool(values["opts"].get("force"))
    platforms = [p for p in ("linux", "windows") if values["platforms"].get(p)]

    _, has_release, old_notes, old_assets = existing_release(tag)
    notes = kip.prompt(
        [{"name": "notes", "type": "textarea", "label": "Release notes (Markdown)", "required": True,
          "default": old_notes or default_notes(tag, sha), "remember": False}],
        id="notes", title="What is in this release?", submit_label="Next",
    )["notes"].strip()

    summary = (f"{tag} from origin/{tree_data['branch']} @ {sha[:7]} · {' + '.join(platforms)} · "
               f"{'pre-release' if pre else 'stable'}.")
    if has_release:
        summary += f" The current release is deleted, with its files: {', '.join(old_assets) or 'none'}."
    if force:
        summary += " The tag is moved if it exists."
    if not kip.confirm(summary, id="go", title="Build and publish?", danger=force, confirm_label="Publish"):
        kip.done(title="Cancelled", text="Nothing was published.", level="warning")
        return

    items = [{"id": "checkout", "label": "Check out the tree"}]
    items += [{"id": p, "label": f"Build {p.capitalize()}"} for p in platforms]
    items += [{"id": "sign", "label": "Checksums and signature"}, {"id": "publish", "label": "Tag and publish"}]
    kip.steps("run", items)

    WORK.mkdir(parents=True, exist_ok=True)
    tree, out = WORK / "tree", WORK / "out"
    current = "checkout"
    try:
        kip.step("run", current, "running")
        remove_tree(tree)
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir()
        run("git", "worktree", "add", "--detach", str(tree), sha)
        (tree / "dist").mkdir(exist_ok=True)
        (tree / "dist").chmod(0o777)  # o container do Windows roda como outro usuário
        kip.step("run", current, "success", sha[:7])

        for current in platforms:
            kip.step("run", current, "running")
            build(current, tree, pre)
            collect(current, tree / "dist", out, version)
            kip.step("run", current, "success")

        current = "sign"
        kip.step("run", current, "running")
        names = sorted(p.name for p in out.iterdir())
        sums = out / "SHA256SUMS"
        sums.write_text(run("sha256sum", *names, cwd=out).stdout)
        sign(Path(values["key"]).expanduser(), sums)
        kip.step("run", current, "success")

        current = "publish"
        kip.step("run", current, "running")
        url = publish(tag, sha, out, notes, bool(pre), force)
        kip.step("run", current, "success")
    except Exception:
        kip.step("run", current, "error")
        raise
    finally:
        remove_tree(tree)

    kip.done(title=f"Kai {version} published", text=f"Files are also in {out}", level="success",
             actions=[{"type": "open_url", "label": "Open release", "url": url},
                      {"type": "reveal", "label": "Show files", "path": str(out)}])


if __name__ == "__main__":
    try:
        main()
    except (Failure, OSError) as error:
        kip.done(title="Release failed", text=str(error), level="error")
        sys.exit(1)
