#!/usr/bin/env bash
# Linux development build + tests (what CI runs). No QNX SDK needed.
set -eu
make clean
make test
