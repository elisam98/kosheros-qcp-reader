#!/bin/bash
# Compares this decoder with FFmpeg's and feeds it damaged files. Needs gcc, g++, python3 and an ffmpeg
# that has the qcelp decoder. Usage: tests/check.sh [ffmpeg]      (about a minute)
set -e
cd "$(dirname "$0")/.."; FF=${1:-ffmpeg}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; N=tests/verizon-speech.qcp
SAN="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall"
gcc $SAN -c qcelpdec.c -o $T/san.o && g++ -std=c++17 $SAN QcpFile.cpp tests/hostile.cpp $T/san.o -o $T/hostile
gcc -O2 -ffp-contract=off -Wall -c qcelpdec.c -o $T/fast.o && g++ -std=c++17 -O2 QcpFile.cpp tests/qcp2wav.cpp $T/fast.o -o $T/qcp2wav
cp $N $T/0.qcp; for n in 1 2 3 4 5 6; do python3 tests/make_qcp.py $N $T/$n.qcp $n; done
for n in 0 1 2 3 4 5 6; do
  $T/qcp2wav $T/$n.qcp $T/$n.wav >/dev/null; $FF -v error -y -i $T/$n.qcp -f s16le -c:a pcm_s16le $T/$n.raw
  cmp <(tail -c +45 $T/$n.wav) $T/$n.raw && echo "file $n: the same as FFmpeg"
done
for s in 1 2 3 4; do $T/hostile 20 $s $N & done
for j in $(jobs -p); do wait $j; done; echo "damaged files: nothing found"
