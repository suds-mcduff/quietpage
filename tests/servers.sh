#!/bin/bash
# Builds and tests Quietpage (run.sh) also against real Audiobookshelf and Jellyfin servers, started empty for this run and thrown away after.
# usage: servers.sh BOOK.epub (a long one: Moby-Dick)
set -e
cd "$(dirname "$0")/.."; BOOK=$(realpath "$1")
export ENGINE=${ENGINE:-$(command -v podman >/dev/null && echo podman || echo docker)}; p() { $ENGINE "$@"; }
IMAGE=quietpage-build:$(sha256sum tests/Containerfile | cut -c1-12); p image inspect "$IMAGE" >/dev/null 2>&1 || p build -t "$IMAGE" -f tests/Containerfile tests
D=$(mktemp -d "$HOME/.cache/quietpage-servers.XXXX"); N=quietpage-test-$$
trap 'p rm -f $N-abs $N-jf >/dev/null 2>&1; p network rm $N >/dev/null 2>&1; rm -rf "$D"' EXIT
mkdir -p "$D/audio/Test Author/"{"One File","Three Parts"} "$D/ebooks/Herman Melville/Moby Dick"; cp "$BOOK" "$D/ebooks/Herman Melville/Moby Dick/moby-dick.epub"
head -c 12 /dev/urandom | base64 | tr -d '/+=' > "$D/pw"
p run --rm --security-opt label=disable -v "$D/audio/Test Author:/m" -w /m "$IMAGE" bash -ec '
  { printf ";FFMETADATA1\ntitle=One File\nartist=Test Author\nalbum=One File\n"; for i in 0 1 2 3; do printf "[CHAPTER]\nTIMEBASE=1/1\nSTART=%d\nEND=%d\ntitle=Chapter %d\n" $((i*300)) $((i*300+300)) $((i+1)); done; } > /tmp/c
  ffmpeg -loglevel error -f lavfi -i "sine=frequency=330:duration=1200:sample_rate=22050" -i /tmp/c -map_metadata 1 -map 0:a -c:a aac -b:a 32k "One File/One File.m4b" &
  for i in 1 2 3; do ffmpeg -loglevel error -f lavfi -i "sine=frequency=$((200+100*i)):duration=120:sample_rate=22050" -metadata title="Part $i" -metadata album="Three Parts" -metadata artist="Test Author" -metadata track=$i -b:a 32k "Three Parts/0$i.mp3" & done; wait'
p network create $N >/dev/null
p run -d --name $N-abs --network $N --security-opt label=disable -v "$D:/media:ro" ghcr.io/advplyr/audiobookshelf:latest >/dev/null &
p run -d --name $N-jf --network $N --security-opt label=disable -v "$D:/media:ro" docker.io/jellyfin/jellyfin:latest >/dev/null & wait
# First-run setup: one made-up user, one library of audiobooks and one of e-books, then wait until both servers list them.
p run --rm -i --network $N --security-opt label=disable -v "$D/pw:/pw:ro" "$IMAGE" python3 -I - "http://$N-abs" "http://$N-jf:8096" <<'PY'
import json, sys, time, urllib.request as u
A, J = sys.argv[1:]; pw = open('/pw').read().strip(); libs = (('Audiobooks', '/media/audio'), ('Books', '/media/ebooks'))
Z = 'MediaBrowser Client="Setup", Device="Setup", DeviceId="setup", Version="1"'
def call(m, url, body=None, **h):
    with u.urlopen(u.Request(url, method=m, data=None if body is None else json.dumps(body).encode(), headers={'Content-Type': 'application/json', **h}), timeout=30) as r: d = r.read()
    try: return json.loads(d)
    except ValueError: return None
def until(what, f):
    for _ in range(90):
        try:
            if r := f(): return r
        except OSError: pass
        time.sleep(1)
    sys.exit('gave up waiting for ' + what)
until('Audiobookshelf', lambda: call('GET', A + '/status')); call('POST', A + '/init', {'newRoot': {'username': 'tester', 'password': pw}})
h = {'Authorization': 'Bearer ' + call('POST', A + '/login', {'username': 'tester', 'password': pw}, **{'x-return-tokens': 'true'})['user']['accessToken']}
for name, path in libs: call('POST', f"{A}/api/libraries/{call('POST', A + '/api/libraries', {'name': name, 'folders': [{'fullPath': path}], 'mediaType': 'book', 'provider': 'google'}, **h)['id']}/scan", {}, **h)
until('its books', lambda: sum(call('GET', f"{A}/api/libraries/{l['id']}/items?limit=9", **h)['total'] for l in call('GET', A + '/api/libraries', **h)['libraries']) == 3)
g = {'Authorization': Z}; until('Jellyfin', lambda: call('GET', J + '/Startup/User', **g))
call('POST', J + '/Startup/Configuration', {'UICulture': 'en-US', 'MetadataCountryCode': 'US', 'PreferredMetadataLanguage': 'en'}, **g)
call('POST', J + '/Startup/User', {'Name': 'tester', 'Password': pw}, **g); call('POST', J + '/Startup/Complete', **g)
h = {'Authorization': Z + ', Token="%s"' % call('POST', J + '/Users/AuthenticateByName', {'Username': 'tester', 'Pw': pw}, **g)['AccessToken']}
for name, path in libs: call('POST', f'{J}/Library/VirtualFolders?name={name}&collectionType=books&refreshLibrary=false', {'LibraryOptions': {'EnableInternetProviders': False, 'PathInfos': [{'Path': path}]}}, **h)
call('POST', J + '/Library/Refresh', **h)
until('its books', lambda: call('GET', J + '/Items?recursive=true&includeItemTypes=Book,AudioBook', **h)['TotalRecordCount'] == 5)
PY
SERVER_ARGS="--network $N -e ABS=http://$N-abs -e JF=http://$N-jf:8096 -e SERVERS=/servers -v $D/pw:/servers/pw:ro" tests/run.sh "$BOOK"
