#!/usr/bin/env bash
# Runs the troll mod's automated in-game tests off-screen, several at a time.
#
#   scripts/run-troll-tests.sh [-j N] [-o LOG_DIR] <pvz-portable binary> <game dir> [scenario...]
#
# The binary must be built with -DTROLL_TESTS=ON. The game dir holds main.pak and properties/.
# Every scenario gets its own temporary save folder, so real saves are never touched.
# Exit status: 0 = everything passed, 1 = something failed, 2 = could not run.
set -u

jobs=6
logs=
while getopts "j:o:" opt; do
	case $opt in
		j) jobs=$OPTARG ;;
		o) logs=$OPTARG ;;
		*) exit 2 ;;
	esac
done
shift $((OPTIND - 1))
if [ $# -lt 2 ]; then
	sed -n '4p' "$0" >&2
	exit 2
fi
bin=$(realpath "$1") || exit 2
game=$(realpath "$2") || exit 2
shift 2
[ -x "$bin" ] && [ -f "$game/main.pak" ] || { echo "binary or main.pak not found" >&2; exit 2; }
if ! [[ $jobs =~ ^[1-6]$ ]]; then
	echo "-j must be 1 to 6" >&2
	exit 2
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/troll-tests.XXXXXX") || exit 2
trap 'rm -rf "$work"' EXIT
[ -n "$logs" ] || logs=$work/logs
mkdir -p "$logs" || exit 2
logs=$(realpath "$logs")

export SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy

if [ $# -gt 0 ]; then
	names=("$@")
else
	mapfile -t names < <(timeout 20 "$bin" -trolltest list)
	# Longest first, so they do not hold up the end of the run
	mapfile -t names < <(printf '%s\n' "${names[@]}" | sort -s -k1,1 -t_ | awk '/^soak|^marigold/ {print; next} {rest[n++]=$0} END {for (i=0;i<n;i++) print rest[i]}')
fi
if [ "${#names[@]}" -eq 0 ] || [ -z "${names[0]}" ]; then
	echo "no scenarios; was the binary built with -DTROLL_TESTS=ON?" >&2
	exit 2
fi

run_one() {
	local name=$1 status
	mkdir -p "$work/save-$name"
	timeout -k 3 "${TROLL_TIMEOUT:-60}" nice "$bin" -trolltest "$name" -resdir "$game" -savedir "$work/save-$name" \
		>"$logs/$name.log" 2>&1
	status=$?
	if [ $status -eq 124 ] || [ $status -eq 137 ]; then
		echo "FAIL $name: timed out" >>"$logs/$name.log"
	elif [ $status -gt 1 ]; then
		echo "FAIL $name: crashed or could not start (exit status $status)" >>"$logs/$name.log"
	elif ! grep -aqE "^(PASS|FAIL) $name( |:)" "$logs/$name.log"; then
		echo "FAIL $name: ended without a result (exit status $status)" >>"$logs/$name.log"
	fi
}
export -f run_one
export work logs bin game

start=$SECONDS
printf '%s\n' "${names[@]}" | xargs -P "$jobs" -I{} bash -c 'run_one "$1"' _ {}

passed=0
failed=()
for name in "${names[@]}"; do
	if grep -aqE "^FAIL $name:" "$logs/$name.log" || ! grep -aqE "^PASS $name " "$logs/$name.log"; then
		failed+=("$name")
	else
		passed=$((passed + 1))
	fi
	grep -ahE "^(PASS|FAIL) |assertion failed" "$logs/$name.log"
done
echo
echo "$passed of ${#names[@]} scenarios passed in $((SECONDS - start)) s"
if [ ${#failed[@]} -gt 0 ]; then
	echo "Failed: ${failed[*]}"
	exit 1
fi
