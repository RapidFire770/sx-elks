#!/usr/bin/env bash
# upstream-check.sh - is there anything new in upstream ELKS or Microwindows,
# and do our patches still apply to it?
#
#   tools/upstream-check.sh          report only
#   tools/upstream-check.sh --bump   also point versions.env at the new
#                                    upstream commits (only if every patch
#                                    applies)
#
# For each tree it fetches the upstream master branch (blobless, into
# work/upstream/), lists the commits since the commit in versions.env,
# applies our patches in order on top of master and says which ones fail.
# It also names the newest ELKS release tag. The report is Markdown, so the
# weekly "upstream" workflow can show it as is.
#
# Exit status: 0 if every patch applies (new commits or not), 1 if a patch
# no longer applies (it must be redone against master before the bump; see
# "Making a patch to upstream" in AGENTS.md), 2 on any other error.
#
# After --bump: build both images, boot them in QEMU, commit versions.env
# with a title like "Upstream: ELKS and Nano-X from <date>".
set -euo pipefail

top=$(cd "$(dirname "$0")/.." && pwd)
. "$top/versions.env"
wd=$top/work/upstream
mkdir -p "$wd"

bump=0
[ "${1:-}" = --bump ] && bump=1

failed=0
new_elks= new_mwin=

# check <name> <repo> <pinned commit> <patch dir> <dir>
# sets head_<name> to upstream master's commit
check() {
    local name=$1 repo=$2 pinned=$3 pdir=$4 dir=$wd/$5 head n p
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
        git -C "$dir" remote add origin "$repo"
    fi
    git -C "$dir" fetch -q --filter=blob:none --tags origin master
    head=$(git -C "$dir" rev-parse FETCH_HEAD)
    eval "head_$name=$head"
    eval "date_$name=$(git -C "$dir" log -1 --format=%cs "$head")"

    echo "## $name"
    echo
    if [ "$head" = "$pinned" ]; then
        echo "Up to date: \`${pinned:0:8}\`."
    else
        n=$(git -C "$dir" rev-list --count "$pinned..$head" 2>/dev/null || echo "?")
        echo "$n new commits on master since \`${pinned:0:8}\` (master is \`${head:0:8}\`):"
        echo
        git -C "$dir" log --no-merges --date=short \
            --format='- `%h` %ad %s' "$pinned..$head" 2>/dev/null | head -40
        eval "new_$name=1"
    fi
    echo

    git -C "$dir" checkout -q --force "$head"
    git -C "$dir" clean -fdq
    local bad=0
    for p in "$pdir"/*.patch; do
        [ -e "$p" ] || continue
        if ! git -C "$dir" apply "$p" 2>"$wd/err"; then
            [ $bad = 0 ] && { echo "Patches that no longer apply to master:"; echo; }
            bad=1
            echo "- \`$(basename "$p")\`: $(head -1 "$wd/err")"
        fi
    done
    if [ $bad = 0 ]; then
        echo "All $(ls "$pdir"/*.patch | wc -l) patches in \`${pdir#$top/}\` apply to master."
    else
        failed=1
    fi
    git -C "$dir" checkout -q --force "$head"
    git -C "$dir" clean -fdq
    echo
}

{
    check elks "$ELKS_REPO" "$ELKS_COMMIT" "$top/patches/elks" elks
    tag=$(git -C "$wd/elks" tag --list 'v*' --sort=-creatordate | head -1)
    [ -n "$tag" ] && echo "Newest ELKS release: \`$tag\`." && echo
    check mwin "$MWIN_REPO" "$MWIN_COMMIT" "$top/patches/microwindows" microwindows
} || exit 2

if [ $bump = 1 ]; then
    if [ $failed = 1 ]; then
        echo "Not bumped: fix the patches above first."
    elif [ -z "$new_elks$new_mwin" ]; then
        echo "Nothing to bump."
    else
        f=$top/versions.env
        if [ -n "$new_elks" ]; then
            sed -i "s/^ELKS_COMMIT=.*/ELKS_COMMIT=$head_elks        # master, $date_elks/" "$f"
        fi
        if [ -n "$new_mwin" ]; then
            sed -i "s/^MWIN_COMMIT=.*/MWIN_COMMIT=$head_mwin        # master, $date_mwin/" "$f"
        fi
        echo "versions.env now points at upstream master. Build both images and"
        echo "check them in QEMU before committing it."
    fi
fi
exit $failed
