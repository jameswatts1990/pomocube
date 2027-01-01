#!/usr/bin/env bash
# Publishes this repository's tree at a ref to the public repository, as one
# new commit on its main: every file except the paths .gitattributes marks
# export-ignore. Run by .github/workflows/publish-public.yml on every push to
# main and every release tag; docs/PUBLISHING.md has the set-up.
#
#   scripts/publish_public.sh <public-repo-url> <ref>
#
# A ref named vX.Y.Z is a release: the public commit is tagged with it, and
# that tag's push runs the public repository's release and installer
# workflows. Any other ref - main, a commit - only moves the public main.
#
# DRY_RUN=1 builds the commit and pushes nothing. ALLOW_FOREIGN=1 publishes
# over a public main whose last commit did not come from here (see below).
set -euo pipefail

url=${1:?usage: publish_public.sh <public-repo-url> <ref>}
ref=${2:?usage: publish_public.sh <public-repo-url> <ref>}
branch=main
root=$(git rev-parse --show-toplevel)
commit=$(git -C "$root" rev-parse --verify --quiet "$ref^{commit}") ||
  { echo "publish: no commit named $ref here" >&2; exit 1; }
tag=""
if [[ $ref =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then tag=$ref; fi

# The paths kept private, read from this checkout's .gitattributes - the one
# git archive is told to honour, so a ref from before the file existed (2.1.1
# itself) still leaves them out.
mapfile -t private < <(awk '!/^#/ && $2 == "export-ignore" { sub(/^\//, "", $1); print $1 }' \
  "$root/.gitattributes")
if [[ ${#private[@]} -eq 0 || ! " ${private[*]} " == *" CLAUDE.md "* ]]; then
  echo "publish: .gitattributes names nothing private; refusing" >&2
  exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
public=$work/public

# An empty public repository has no main yet: ls-remote says so with status 2.
# Any other failure - no access, no such repository - stops here.
existing=1
git ls-remote --exit-code --heads "$url" "$branch" >/dev/null || {
  status=$?
  [[ $status -eq 2 ]] || exit "$status"
  existing=0
}

# A release tag is never moved once public: cubes and the installer name it.
if [[ -n $tag ]] && git ls-remote --exit-code --tags "$url" "refs/tags/$tag" >/dev/null 2>&1; then
  echo "publish: $tag is already public; nothing to do"
  exit 0
fi

if [[ $existing -eq 1 ]]; then
  git clone --quiet --depth 1 --branch "$branch" "$url" "$public"
  # The public main takes commits from here only. One that did not come from
  # here - a pull request merged on the public side - would be undone in
  # silence by the next snapshot, so stop and let it be brought here first.
  if ! git -C "$public" log -1 --format=%B | grep -q '^Published-from: [0-9a-f]\{40\}$'; then
    if [[ ${ALLOW_FOREIGN:-0} != 1 ]]; then
      echo "publish: the public $branch ends in a commit that was not published" >&2
      echo "from here. Bring that change into this repository, then publish once" >&2
      echo "with allow_foreign ticked (docs/PUBLISHING.md, Public pull requests)." >&2
      exit 1
    fi
  fi
  find "$public" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
else
  git init --quiet --initial-branch "$branch" "$public"
  git -C "$public" remote add origin "$url"
fi

git -C "$root" archive --worktree-attributes --format=tar "$commit" | tar -x -C "$public"

for path in "${private[@]}"; do
  if [[ -e $public/$path ]]; then
    echo "publish: $path would have been published; refusing" >&2
    exit 1
  fi
done

export GIT_AUTHOR_NAME=jameswatts1990
export GIT_AUTHOR_EMAIL=35815189+jameswatts1990@users.noreply.github.com
export GIT_COMMITTER_NAME=$GIT_AUTHOR_NAME
export GIT_COMMITTER_EMAIL=$GIT_AUTHOR_EMAIL

cd "$public"
git add -A
# The commit the public main was last published from, if any.
from=""
if [[ $existing -eq 1 ]]; then
  from=$(git log -1 --format=%B | sed -n 's/^Published-from: \([0-9a-f]\{40\}\)$/\1/p' | tail -n 1)
fi
# A release older than what the public main already holds - its tag pushed
# after later work was published - is committed off to the side and tagged
# there, so main never steps back.
move_main=1
if [[ -n $tag && -n $from && $from != "$commit" ]] &&
  git -C "$root" merge-base --is-ancestor "$commit" "$from" 2>/dev/null; then
  move_main=0
fi

made=0
if [[ $existing -eq 1 ]] && git diff --cached --quiet; then
  echo "publish: the public $branch already holds this tree"
else
  subject="Update from development"
  [[ -n $tag ]] && subject="Pomocube ${tag#v}"
  git commit --quiet -m "$subject" -m "Published-from: $commit"
  made=1
  echo "publish: $(git log -1 --format='%h %s')"
fi
[[ -n $tag ]] && git tag -a "$tag" -m "Pomocube ${tag#v}"

if [[ ${DRY_RUN:-0} == 1 ]]; then
  echo "publish: dry run, nothing pushed. Top level of the public tree:"
  ls -A "$public" | grep -v '^\.git$' | tr '\n' ' '
  echo
  exit 0
fi
# The branch first, so the tag's push - which starts the release - finds its
# commit on main.
if [[ $made -eq 1 && $move_main -eq 1 ]]; then
  git push --quiet origin "HEAD:refs/heads/$branch"
  echo "publish: pushed $branch"
fi
if [[ -n $tag ]]; then
  git push --quiet origin "refs/tags/$tag"
  echo "publish: pushed $tag"
fi
