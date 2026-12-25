#!/bin/bash
# Builds Quietpage and runs its tests, in an Arch container, so nothing is installed on your machine. usage: tests/run.sh [LONG_BOOK.epub]
# Without a book, Moby-Dick is fetched from Project Gutenberg. ENGINE is "podman" or "docker" (default: whichever is there).
set -e
cd "$(dirname "$0")/.."; OUT=${OUT:-$PWD/build/container}; mkdir -p "$OUT"
ENGINE=${ENGINE:-$(command -v podman >/dev/null && echo podman || echo docker)}; IMAGE=quietpage-build:$(sha256sum tests/Containerfile | cut -c1-12)
$ENGINE image inspect "$IMAGE" >/dev/null 2>&1 || $ENGINE build -t "$IMAGE" -f tests/Containerfile tests
BOOK=${1:-$OUT/moby-dick.epub}; [ -e "$BOOK" ] || curl -sfL --retry 3 -o "$BOOK" https://www.gutenberg.org/ebooks/2701.epub3.images
$ENGINE run --rm --security-opt label=disable $SERVER_ARGS -v "$PWD:/src:ro" -v "$OUT:/out" -v "$(realpath "$BOOK"):/book.epub:ro" "$IMAGE" bash -ec '
  cmake -S /src -B /out/build -DCMAKE_INSTALL_PREFIX=/usr -DFONT_DOWNLOADS=/out/font-downloads >/dev/null
  cmake --build /out/build -j"$(nproc)" >/tmp/build.log 2>&1 || { grep -A3 error /tmp/build.log; exit 1; }; grep -A3 warning: /tmp/build.log || true
  # Every test is independent, so they run side by side; each has its own temporary folder.
  cmake --install /out/build >/dev/null; export BOOK=/book.epub SHARE=/usr/share/quietpage QT_QPA_PLATFORM=offscreen
  # The lock test asks for a real password, so it runs as a user made up for it.
  useradd -m tester; export LOCK_PW=$(head -c 9 /dev/urandom | base64); echo "tester:$LOCK_PW" | chpasswd
  su tester -s /bin/bash -c "/out/build/tst_more lock" >/tmp/lock.log 2>&1 && echo ok lock || { echo FAILED lock; cat /tmp/lock.log; exit 1; }; unset LOCK_PW
  for t in tst_reader tst_audio tst_more; do /out/build/$t -functions | tr -d "()" | sed "s/^server$/server:Audiobookshelf\nserver:Jellyfin/; s/^share$/share:webdav\nshare:sftp\nshare:smb/; /^lock$/d" | sed "s/^/$t /"; done |
    xargs -P6 -L1 sh -c "/out/build/\$0 \$1 >/tmp/\$1.log 2>&1 && echo ok \$1 || { echo FAILED \$1; grep -A4 -E \"FAIL|QFATAL|Loc:|Stack trace\" /tmp/\$1.log; exit 1; }"'
