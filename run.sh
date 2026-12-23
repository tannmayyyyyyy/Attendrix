#!/bin/sh
cd "$(dirname "$0")" || exit 1
gcc -std=gnu99 tracker.c -o tracker && gcc -std=gnu99 server.c -o server && ./server
