#!/bin/bash
# Stillz: the measurements under the address and undefined-behaviour sanitizers (Linux / WSL). From the plugin folder.
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I../../framework tests/probe.cpp -o /tmp/stillz_probe || exit 1
for k in 0 1 2 3 4 5 6 7; do (timeout 170 /tmp/stillz_probe $k > /tmp/stillz_$k.txt 2>&1; echo "section $k exit $?") & done; wait
grep -hE "ERROR|runtime error|SUMMARY" /tmp/stillz_?.txt | sort | uniq -c | head -20; echo "asan done"
