# Publishing

Kept in the development repository only (`.gitattributes`, export-ignore).

Development happens in a private repository, `jameswatts1990/pomocube-dev`.
The public one, `jameswatts1990/pomocube`, receives a snapshot of it: every
push to main here becomes one commit there, without `CLAUDE.md`, the plans or
the publishing machinery itself. A `vX.Y.Z` tag pushed here is published and
tagged there, and that tag starts the public repository's release and
installer builds - which is where the cube's update check, the installer and
the focus lock downloads look.

The public repository has to keep the name `pomocube`: the firmware has it
built in (the release check, the releases page, the bug-report form, the
installer's Pages address, the focus lock's downloads).

## Moving to two repositories

Do it in one sitting. From step 2 until the first release lands in step 7,
the installer and the cube's update check point at a repository with no
release in it.

1. **Merge what is open.** Merge every pull request you want kept into main
   and make sure nothing you need is only on your computer.

2. **Rename this repository and make it private.** Settings, General:
   *Repository name* `pomocube-dev`, **Rename**. Then, at the bottom, *Change
   repository visibility* to **Private**. Its Pages site stops; the public
   repository serves it from step 7.

3. **Point every clone at the new name**, on every computer:

   ```bash
   git remote set-url origin https://github.com/jameswatts1990/pomocube-dev.git
   ```

   Until step 4 the old name redirects here. After it, the old name *is* the
   public repository, and a clone still pointing at it would push development
   work there.

4. **Create the public repository.** New repository: owner
   `jameswatts1990`, name `pomocube`, **Public**, and nothing else - no
   README, licence or `.gitignore`. It must start empty.

5. **Give this repository a key to push there.** On your computer:

   ```bash
   ssh-keygen -t ed25519 -N "" -C "pomocube publish" -f pomocube-publish
   ```

   - Public repository, Settings, **Deploy keys**, *Add deploy key*: title
     `publish from pomocube-dev`, paste `pomocube-publish.pub`, tick **Allow
     write access**.
   - This repository, Settings, *Secrets and variables*, **Actions**, *New
     repository secret*: name `PUBLIC_REPO_DEPLOY_KEY`, paste the whole of
     `pomocube-publish` (the file without `.pub`).
   - Delete both files from your computer.

   A push made with a deploy key starts the public repository's workflows,
   which is what makes a tag release itself there.

6. **Set up the public repository** before anything is published to it:
   - Settings, **Pages**: *Source* **GitHub Actions**.
   - Settings, **Environments**, `github-pages`, *Deployment branches and
     tags*: **Add deployment branch or tag rule**, *Tag*, `v*`. Without it
     GitHub refuses to deploy the installer from a release tag. (The
     environment appears once Pages is set to GitHub Actions.)
   - Settings, *Advanced Security* (or *Code security*): **Private
     vulnerability reporting**, *Enable*. `SECURITY.md` sends reporters there.
   - Settings, General, *Features*: untick **Wikis**. Leave **Issues** on.

7. **Publish 2.1.1.** This repository, Actions, *Publish to the public
   repository*, **Run workflow**, `ref` `v2.1.1`. It commits 2.1.1's tree to
   the public main and tags it `v2.1.1`, and the tag runs the public
   repository's *Release firmware* and *Build and publish browser flasher*.
   Wait for both to go green: Releases shows v2.1.1 with its three files, and
   https://jameswatts1990.github.io/pomocube/ shows the installer.

   2.1.1's own release workflow predates the release text being taken from
   `RELEASE_NOTES.md`, so paste the `## 2.1.1` section into that release by
   hand (Releases, v2.1.1, edit).

8. **Publish main.** Run the workflow again with `ref` `main`. From here on
   every push to main publishes by itself.

9. **Check from a cube.** Device, *Firmware update*: with *Release notice*
   on, it says the cube runs the newest release. That is the release check
   reaching the public repository.

10. **Point Claude Code at the new name.** Sessions and environments that
    name `jameswatts1990/pomocube` now reach the public repository; give them
    `jameswatts1990/pomocube-dev` instead.

11. **Tidy the development repository.** Its old releases and Pages settings
    can stay; nothing reads them. Delete the merged branches if you like.

## Day to day

- **Work here.** Branches, pull requests, CLAUDE.md and the plans are all in
  this repository. Merging to main publishes.
- **Release.** Move `## Unreleased` in `RELEASE_NOTES.md` to `## X.Y.Z`, bump
  `FirmwareInfo.h` (and the focus lock's version if its code changed), run the
  checks, merge, then tag main and push the tag:

  ```bash
  git tag vX.Y.Z
  ```

  ```bash
  git push origin vX.Y.Z
  ```

  The public repository builds the release, with its text taken from that
  section of `RELEASE_NOTES.md`, and redeploys the installer. A tag that is
  already public is never moved.
- **Keep a new file private.** Add its path to `.gitattributes` with
  `export-ignore`, one literal path per line. The publish refuses to run if
  a path listed there would reach the public repository.
- **What the public commits carry.** The author is the account's GitHub
  no-reply address, the subject is *Update from development* or *Pomocube
  X.Y.Z*, and a `Published-from:` line names the commit here. Nothing else of
  this repository's history goes across.

## Public pull requests

The public main takes commits from the publish only. A pull request there is
brought into this repository instead:

```bash
git fetch https://github.com/jameswatts1990/pomocube.git pull/N/head:public-pr-N
```

```bash
git cherry-pick public-pr-N~K..public-pr-N
```

where `K` is the number of commits in it (or apply its *.patch* view with
`git am`), then merge as usual and close the public pull request with a note
that it shipped. If a pull request was merged on the public side by mistake,
the next publish stops rather than undo it; bring the change here, then run
the workflow by hand with **allow_foreign** ticked, once.

## If the publish fails

- *The PUBLIC_REPO_DEPLOY_KEY secret is not set*: step 5.
- *Host key verification failed*: GitHub changed its SSH host key. Replace
  the pinned line in `publish-public.yml` with the `ssh-ed25519` one from
  GitHub's documentation, *GitHub's SSH key fingerprints*.
- *would have been published; refusing*: `.gitattributes` and the tree
  disagree - a private path is no longer export-ignored. Fix the attribute.
- *ends in a commit that was not published from here*: see Public pull
  requests.
