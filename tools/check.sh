#!/bin/sh
# tools/check.sh: every script of examples/ compiled on this computer with
# the names the adapter gives the scripts (tools/hostcheck/lscheck: the
# compiler of compiler/, bindings.inc from adapter/*.cpp), as `livescript
# check` does on the board. Exit status 1 when one does not compile.
cd "$(dirname "$0")/.." || exit 1
if ! out=$(make -C tools/hostcheck 2>&1); then
    echo "$out" | tail -20
    echo "check: lscheck does not build"
    exit 1
fi
good=0
bad=0
for f in $(find examples -name '*.sc' | sort); do
    if out=$(tools/hostcheck/lscheck "$f" 2>&1); then
        good=$((good + 1))
    else
        echo "FAIL $f: $(echo "$out" | tail -2 | tr '\n' ' ')"
        bad=$((bad + 1))
    fi
done
echo "$good compile, $bad do not"
[ "$bad" -eq 0 ] || exit 1
echo "check: all good"
