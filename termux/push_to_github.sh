#!/data/data/com.termux/files/usr/bin/bash
set -e
REPO_URL="$1"
if [ -z "$REPO_URL" ]; then
  echo "Usage: bash termux/push_to_github.sh https://github.com/USERNAME/REPO.git"
  exit 1
fi
cd "$(dirname "$0")/.."
git init
git add .
git commit -m "Initial PS2 homebrew deduction game with AI & free online server"
git branch -M main
git remote remove origin 2>/dev/null || true
git remote add origin "$REPO_URL"
git push -u origin main
echo "Done! Check GitHub -> Actions to download the compiled .elf binary!"
