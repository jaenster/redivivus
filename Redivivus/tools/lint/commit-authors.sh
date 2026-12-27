#!/usr/bin/env bash
# Fails when a commit in BASE..HEAD, or the pull request text in PR_BODY, credits Claude:
# as author or committer, in a co-author line, or in a "generated with" line.
# Naming Claude anywhere else is fine.
#
#   Redivivus/tools/lint/commit-authors.sh <base> <head>
set -euo pipefail

base=${1:?usage: commit-authors.sh <base> <head>}
head=${2:?usage: commit-authors.sh <base> <head>}

person='<[^>]*@anthropic\.com>|^claude( |$)'
credit='^[[:space:]]*co-authored-by:.*(claude|anthropic)|generated (with|by) .*claude'
bad=0

commits=$(git rev-list "$base..$head")
for c in $commits; do
  why=''
  if grep -qiE "$person" <<<"$(git show -s --format='%an <%ae>%n%cn <%ce>' "$c")"; then
    why='author or committer'
  fi
  if grep -qiE "$credit" <<<"$(git show -s --format=%B "$c")"; then
    why="${why:+$why, }commit message"
  fi
  if [ -n "$why" ]; then
    echo "$(git show -s --format='%h %s' "$c")  [$why]"
    bad=1
  fi
done

if grep -qiE "$credit" <<<"${PR_BODY:-}"; then
  echo 'the pull request description'
  bad=1
fi

if [ "$bad" = 1 ]; then
  echo
  echo 'Commits here carry the name of the person who sends them, so please take Claude out of the'
  echo 'above and push again. CONTRIBUTING.md, "Commits", has a command that does it.'
  exit 1
fi
echo 'No commit credits Claude.'
