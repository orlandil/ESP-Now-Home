#!/bin/sh
# Compila il programma per tutti i sistemi in finder/dist (serve Go: https://go.dev/dl/).
# Windows: -H windowsgui = niente finestra nera. Mac: un file per Apple Silicon (M1 e dopo) e uno per Intel.
set -e
cd "$(dirname "$0")"
mkdir -p dist
export CGO_ENABLED=0
N=esp-now-home-finder
c() { GOOS=$1 GOARCH=$2 go build -trimpath -ldflags "-s -w $4" -o "dist/$3" . ; }
c windows amd64 $N-windows.exe "-H windowsgui"
c darwin arm64 $N-mac-apple-silicon
c darwin amd64 $N-mac-intel
c linux amd64 $N-linux-x64
c linux arm64 $N-linux-arm64
ls -l dist
