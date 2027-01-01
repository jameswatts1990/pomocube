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

This guide moves to that arrangement and then ships the next update through
it. It takes about an hour and a half, most of it waiting for builds.

| Part | What happens | Roughly |
| --- | --- | --- |
| [A](#part-a-get-everything-into-main) | The open work goes into main, while this is still one repository | 15 min |
| [B](#part-b-split-into-two-repositories) | This repository becomes `pomocube-dev`, private; an empty public `pomocube` is made and set up | 20 min |
| [C](#part-c-the-first-publish) | 2.1.1 and then main are published; the public repository builds the 2.1.1 release and the installer | 25 min |
| [D](#part-d-release-the-next-update-212) | The next update, 2.1.2 with focus lock 0.8.2, is tested on the cube and released | 30 min, plus the bench checks |
| [E](#part-e-after-the-move) | Claude Code and the old branches | 5 min |

Do parts B and C in one sitting. Between renaming this repository and the
2.1.1 release landing in the public one, the installer page and the cube's
release notice point at a repository with no release in it. Nothing breaks on
a cube - the notice says it could not reach GitHub - but anyone opening the
installer in that window finds nothing there.

The next update is 2.1.2, with focus lock 0.8.2. It is already prepared in
the branch A1 merges: part D builds it, tests it on the cube and releases it.

**What you need:** a computer with git (the commands below) or GitHub
Desktop, signed in to GitHub; the cube, on 2.1.1, on USB power; and for part D
the Arduino command-line build the repository already uses
(`scripts/build-release.ps1`).

---

## Part A: get everything into main

Nothing in this part publishes anything: the publish workflow does not run in
a repository named `pomocube`, and releases only build from tags.

**A1. Merge the open work.** On GitHub, in this repository:

1. **Pull requests**, **New pull request**.
2. *base:* `main`, *compare:* `claude/cool-pasteur-wwe55i`, **Create pull
   request**, then **Create pull request** again.
3. Wait for the **Verify Arduino firmware** check to go green (about ten
   minutes), then **Merge pull request**, **Confirm merge**.
4. Merge anything else you want kept, your MakerWorld change included.

**A2. Leave nothing only on your computer.** In each clone you use:

```bash
git status
```

Commit and push anything you want kept. Work on branches that are not merged
is fine: branches move with the repository in B1.

---

## Part B: split into two repositories

**B1. Rename this repository.** Settings, **General**. Under *Repository
name*, type `pomocube-dev` and press **Rename**.

GitHub redirects the old name to the new one - until B5 creates a new
repository under the old name. From then on, `jameswatts1990/pomocube` means
the public repository.

**B2. Make it private.** Still on Settings, **General**, at the bottom in the
*Danger Zone*: **Change visibility**, **Change to private**, and confirm with
the repository's name.

**B3. Switch off its installer site.** Settings, **Pages**. If a site is still
shown as published, choose **Unpublish site**. (On a free account GitHub does
this itself when a repository goes private; on a paid one the site would stay
up at `…/pomocube-dev/`.)

**B4. Point every clone at the new name.** On every computer with a clone,
in that clone's folder. If you cloned over HTTPS:

```bash
git remote set-url origin https://github.com/jameswatts1990/pomocube-dev.git
```

If you cloned over SSH:

```bash
git remote set-url origin git@github.com:jameswatts1990/pomocube-dev.git
```

Then check it:

```bash
git remote -v
```

Both lines must say `pomocube-dev`. In GitHub Desktop: **Repository**,
**Repository settings**, **Remote**, and change the URL there.

This matters more than it looks. After B5, a clone still pointing at
`jameswatts1990/pomocube` would push your development branches - and
`CLAUDE.md` with them - into the public repository.

**B5. Create the public repository.** Go to https://github.com/new:

- *Owner* `jameswatts1990`, *Repository name* `pomocube`.
- *Description*, for example: *A desk cube that times your focus: turn a
  numbered face up to start.*
- **Public**.
- Leave **Add a README file** unticked, *.gitignore* at **None** and
  *licence* at **None**. It must start empty: the first publish refuses a
  repository with a commit it did not make.
- **Create repository**. GitHub shows its *Quick setup* page; push nothing.

**B6. Give this repository a key to push there.** On your computer, in any
folder outside the clone (PowerShell, Terminal or Git Bash all have
`ssh-keygen`):

```bash
ssh-keygen -t ed25519 -C "pomocube publish" -f pomocube-publish
```

Press Enter twice when it asks for a passphrase, so the key has none (a
workflow cannot type one). That writes two files: `pomocube-publish` (the
private key) and `pomocube-publish.pub` (the public one).

1. In the **public** repository: Settings, **Deploy keys**, **Add deploy
   key**. *Title* `publish from pomocube-dev`; *Key*: the whole of
   `pomocube-publish.pub` (open it in Notepad or any text editor and copy
   the one line); tick **Allow write access**; **Add key**.
2. In **this** repository (`pomocube-dev`): Settings, **Secrets and
   variables**, **Actions**, **New repository secret**. *Name*
   `PUBLIC_REPO_DEPLOY_KEY`; *Secret*: the whole of `pomocube-publish`,
   from `-----BEGIN OPENSSH PRIVATE KEY-----` to `-----END OPENSSH PRIVATE
   KEY-----` inclusive; **Add secret**.
3. Delete both files from your computer. If the key is ever needed again,
   make a new pair and replace both halves.

The key can push to the public repository and nothing else. A push made with
it starts the public repository's workflows, which is what lets a tag release
itself there.

**B7. Set up the public repository.** In the public repository's Settings:

- **Pages**: under *Build and deployment*, *Source* **GitHub Actions**.
- **Environments**, `github-pages`, *Deployment branches and tags*: if it is
  set to *Selected branches and tags*, **Add deployment branch or tag rule**,
  *Ref type* **Tag**, *Name pattern* `v*`, **Add rule**. Without this rule
  GitHub refuses to deploy the installer from a release tag.
- **Advanced Security** (called *Code security* on some accounts): *Private
  vulnerability reporting*, **Enable**. `SECURITY.md` sends people there.
- **General**, *Features*: untick **Wikis**. Leave **Issues** on. Untick
  **Projects** and **Discussions** unless you want them.

Then, on the repository's front page, the cog beside **About**: *Website*
`https://jameswatts1990.github.io/pomocube/`, a few *Topics* if you like
(`esp32`, `pomodoro`, `focus-timer`, `arduino`), **Save changes**.

If GitHub will not offer the Pages source or the `github-pages` environment
while the repository is empty, carry on with C1 and come back to them in C2.

---

## Part C: the first publish

**C1. Publish 2.1.1.** In this repository (`pomocube-dev`): **Actions**,
*Publish to the public repository* in the list on the left, **Run workflow**.

- *Use workflow from*: **Branch: main**.
- *ref*: `v2.1.1`.
- *allow_foreign*: leave unticked.
- **Run workflow**.

It takes about a minute. Open the run and its *Publish* step: it ends with
`publish: pushed main` and `publish: pushed v2.1.1`. The public repository
now holds one commit, *Pomocube 2.1.1*, tagged `v2.1.1` - 2.1.1's source,
without the private files.

**C2. Let the public repository build 2.1.1.** The tag starts two workflows
there; open the public repository's **Actions** tab:

- **Release firmware** (about ten minutes: it installs the ESP32 core and
  compiles) makes the v2.1.1 release with its three files.
- **Build and publish browser flasher** (about the same) builds the installer
  and deploys it to Pages.
- **Verify Arduino firmware** also runs, for the push to main.

If the flasher fails at *deploy* - *not allowed to deploy to github-pages*, or
Pages not enabled - finish the Pages and environment items of B7, then open
that failed run and choose **Re-run all jobs**.

**C3. Give the 2.1.1 release its text.** 2.1.1's own release workflow predates
taking the text from `RELEASE_NOTES.md`, so its release only says *Full
Changelog*. Public repository, **Releases**, v2.1.1, the pencil (**Edit**):
replace the text with everything under `## 2.1.1` in `RELEASE_NOTES.md`, down
to the next `##` heading (not the heading itself). Check **Set as the latest
release** is ticked, then **Update release**. Later releases fill this in
themselves.

**C4. Check the installer.** Open https://jameswatts1990.github.io/pomocube/
(reload if it shows the old page; Pages can take a minute). The chip at the
top says *Firmware v2.1.1*.

**C5. Publish main.** Back in this repository: **Actions**, *Publish to the
public repository*, **Run workflow**, *ref* `main`, **Run workflow**. The log
ends `publish: pushed main`, and the public repository gains *Update from
development* on top of *Pomocube 2.1.1*: today's README, guides and tests.

From now on every merge to main here publishes by itself, within a minute.

**C6. Look over the public repository.** On its front page:

- There is no `CLAUDE.md`, and `docs/` holds no `ROADMAP_V2.md`,
  `RELEASE_BATCH_PLAN.md`, `RELEASE_REVIEW_PLAN.md`, `ONBOARDING_PLAN.md` or
  `PUBLISHING.md`. (The publish refuses to run if any would go across, so
  this is a second look, not the only one.)
- The README shows, and `SECURITY.md` is there.
- **Actions**: *Verify Arduino firmware* goes green on the new commit.
- The commits are by `jameswatts1990`, with the GitHub no-reply address:
  none of this repository's history or email addresses went across.

**C7. Check from the cube.** On the cube's web app: **Device**, *Firmware
update*, with *Release notice* on. It says the cube runs 2.1.1, the newest
release: the cube's release check reaches the public repository.

The move is done. Part D ships the fixes under `## 2.1.2`.

---

## Part D: release the next update (2.1.2)

**D1. Build the release.** 2.1.2 is already prepared: the branch merged in
A1 holds the new version numbers, its notes under `## 2.1.2` in
`RELEASE_NOTES.md`, and its bench checks under *Checks for 2.1.2* in
`docs/HARDWARE_TEST_PLAN.md`. Build it from main, in your clone:

```bash
git checkout main
```

```bash
git pull
```

```bash
pwsh scripts/verify_all.ps1
```

```bash
pwsh scripts/build-release.ps1
```

`verify_all` must end with every line *pass*. `build-release` compiles the
firmware and leaves the update image at
`web/flash/firmware/PomoCube-esp32s3.bin` and the focus lock at
`web/flash/focus-lock.zip`.

For a later release, the numbers to change, on a branch, are these;
`release_metadata_test` (in `verify_all`) fails if any of them disagree:

| File | Change |
| --- | --- |
| `ESP32_S3_Pomodoro/FirmwareInfo.h` | `POMO_FIRMWARE_VERSION` |
| `web/flash/manifest.json` | `"version"` |
| `web/flash/index.html` | the chip and the footer (`vX.Y.Z`), and `Pomocube X.Y.Z?` in the two lines of the Confirm Installation figure |
| `web/focus-extension/manifest.json` | `"version"`, whenever the lock's code changed |
| `ESP32_S3_Pomodoro/FocusGuide.h` | the lock's version drawn on the extension card |
| `RELEASE_NOTES.md` | `## Unreleased` to `## X.Y.Z` |
| `docs/HARDWARE_TEST_PLAN.md` | the title, and a *Checks for X.Y.Z* section for what only a board can prove |

Do not touch `tests/compat/`: those files are 2.1.1's, and stay 2.1.1's.

**D2. Test it on the cube before releasing.** The bench checks in
`docs/HARDWARE_TEST_PLAN.md` under *Check for every release after 2.1.1*,
then under *Checks for 2.1.2*, with the image from D1:

1. *Set-up* as the test plan describes, on the cube running 2.1.1: two
   networks, a renamed side, a changed colour and target, a reminder, quiet
   hours, a few timers with one excluded, one trimmed and a note; download
   the settings backup and export the history.
2. **C1, the update**: on the cube's **Device** page, *Firmware update*,
   choose `PomoCube-esp32s3.bin`, type the PIN, **Install update**. It
   restarts and, within a few minutes, confirms itself.
3. **C2, everything kept**: no first-time setup, same PIN, still signed in,
   every setting, figure, exclusion, trim, note and mark as before.
4. **C3, the old files**: the 2.1.1 settings backup restores; the 2.1.1
   history export imports.
5. **C4, the focus lock**: unzip `focus-lock.zip` over the folder the lock
   was loaded from - the same folder, overwriting - then in
   `chrome://extensions` press the lock's reload arrow. The settings page
   stays shut, and the link and lists are as they were. (Chrome knows an
   unpacked extension by its folder: unzipped anywhere else, it is a new
   extension with empty settings.)

Then R1 to R7 there, the checks this release's own changes need. The two
that matter most:

6. **R1, setup from a phone.** 2.1.2 refuses forms sent from another website,
   so first-time setup from a phone's sign-in pop-up is the case to prove. On a
   spare board, or on this cube after a factory reset (Device, *Factory
   reset*; restore the backup afterwards): run first-time setup from an
   iPhone, then again from an Android phone, each through the pop-up that
   appears on joining the cube's network. Every step must save. If any step
   answers *This form came from another website*, stop: do not release, and
   report what the phone did.
7. **R3, the PIN.** Device no longer shows the PIN; long-press the glass and
   tap **Device PIN** on the ring to read it there.

If anything fails, fix it on a branch, merge it, rebuild, and test again.

**D3. Check main is published.** C5 published main with the 2.1.2 source,
and installers and releases build only from tags, so nobody has been offered
2.1.2 yet. If you merged fixes after D2, each merge published by itself: in
this repository, **Actions**, the newest *Publish to the public repository* run
is green and its log ends `publish: pushed main`.

Wait for the newest run to finish before D4. A tag pushed while it is still
running can race it to the public main.

**D4. Tag the release.** In your clone:

```bash
git checkout main
```

```bash
git pull
```

```bash
git tag v2.1.2
```

```bash
git push origin v2.1.2
```

In GitHub Desktop: **History**, right-click the merge commit at the top,
**Create Tag…**, `v2.1.2`, **Create Tag**, then **Push origin**.

Do not make the tag through **Releases** on this repository's website: that
would make a release here, where nobody looks.

**D5. Watch it go out.** In this repository, **Actions**: the publish run for
`v2.1.2` logs `publish: the public main already holds this tree` and
`publish: pushed v2.1.2`. In the public repository, **Actions**: *Release
firmware* and *Build and publish browser flasher* both go green (about ten
minutes each).

**D6. Check the release.** Public repository, **Releases**:

- v2.1.2 is marked **Latest**, with `PomoCube-esp32s3-v2.1.2-full.bin`,
  `PomoCube-esp32s3-v2.1.2-app.bin` and `PomoCube-esp32s3-v2.1.2.elf`.
- Its text is the `## 2.1.2` section of `RELEASE_NOTES.md`. (If the release
  workflow failed with *RELEASE_NOTES.md has no '## 2.1.2' section*, that
  heading is missing from main: fix it in a pull request here, merge, then
  re-run the failed workflow in the public repository.)
- The installer page says *Firmware v2.1.2*, and its focus lock download
  (`…/pomocube/focus-lock.zip`) unzips to a `manifest.json` saying `0.8.2`.

**D7. Update your cube.** It already runs 2.1.2 if you installed the test
image in D2: the test build and the release are built from the same source,
so there is nothing to do, and Device's release notice says it is on the
newest release. Any other cube: **Device**, *Firmware update*; the release
notice links the release; download `PomoCube-esp32s3-v2.1.2-app.bin` and
**Install update**. For the focus lock in each browser, as in D2 step 5: the
new zip unzipped over the same folder, then the reload arrow.

---

## Part E: after the move

**E1. Claude Code.** Start new sessions with `jameswatts1990/pomocube-dev`
selected. A session or environment set up before the move names
`jameswatts1990/pomocube`, which is now the public repository: do not carry
on in one, since a branch it pushes would land there. Your access follows the
rename; if a new session cannot reach `pomocube-dev`, check the Claude GitHub
app's repository access under GitHub's Settings, **Applications**.

**E2. Old branches (optional).** The leftover branches only matter here, in
private. To delete them all at once, in a clone pointing at `pomocube-dev`
(`claude/upbeat-maxwell-5ikxl3` is the one unmerged: roadmap drafts that were
later replaced):

```bash
git push origin --delete claude/admiring-fermi-objaop claude/affectionate-faraday-4p5kkh claude/blissful-goldberg-yffa9p claude/buzzer-startup-test claude/cool-hamilton-ckxja5 claude/determined-bardeen-8joxl5 claude/eloquent-hopper-uybckk claude/focused-dirac-5oc86z claude/great-curie-rlv5qi claude/kind-ritchie-qparju claude/laughing-dirac-313cx0 claude/laughing-gates-czda1r claude/practical-bohr-u172iv claude/remove-buzzer claude/stoic-goodall-ms53jt claude/upbeat-maxwell-5ikxl3 claude/wizardly-albattani-xj24r3 claude/wizardly-sanderson-fa056c claude/wonderful-albattani-hr5l8m claude/zealous-wright-wxxh2c release/v1.5.0 release/v2.1.0 release/v2.1.1
```

**E3. This repository's old releases** (v1.x to v2.1.1) stay here, private.
Nothing reads them: cubes and the installer look in the public repository.

---

## Day to day

- **Work here.** Branches, pull requests, CLAUDE.md and the plans are all in
  this repository. Merging to main publishes, within a minute.
- **Release.** As part D: bump the versions and turn `## Unreleased` into
  `## X.Y.Z` on a branch, test on the cube, merge, wait for the publish, then
  tag main `vX.Y.Z` and push the tag. The public repository builds the
  release, with its text taken from that section of `RELEASE_NOTES.md`, and
  redeploys the installer. A tag that is already public is never moved.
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

where `N` is the pull request's number and `K` the number of commits in it
(or apply its *.patch* view with `git am`), then merge as usual and close the
public pull request with a note that it shipped. If a pull request was merged
on the public side by mistake, the next publish stops rather than undo it;
bring the change here, then run the workflow by hand with **allow_foreign**
ticked, once.

## If the publish fails

- *The PUBLIC_REPO_DEPLOY_KEY secret is not set*: B6, step 2.
- *Permission denied (publickey)* or *ERROR: The key you are authenticating
  with has been marked as read only*: the deploy key is missing from the
  public repository, or **Allow write access** was not ticked (B6, step 1).
- *Host key verification failed*: GitHub changed its SSH host key. Replace
  the pinned line in `publish-public.yml` with the `ssh-ed25519` one from
  GitHub's documentation, *GitHub's SSH key fingerprints*.
- *would have been published; refusing*: `.gitattributes` and the tree
  disagree - a private path is no longer export-ignored. Fix the attribute.
- *ends in a commit that was not published from here*: see Public pull
  requests. On the very first publish, it means the public repository was not
  created empty (B5): delete it and create it again, empty.
- A tag's run failed while main's was still going: run the workflow by hand
  with *ref* set to the tag.
