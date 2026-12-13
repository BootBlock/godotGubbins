# Sourced by the hooks: sets PYTHON to the first interpreter that really runs Python 3.11 or later
# (on Windows, "python3" may be a store stub that only prints a message).
PYTHON=""
for candidate in python3 python py; do
	if "$candidate" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 11) else 1)' >/dev/null 2>&1; then
		PYTHON="$candidate"
		break
	fi
done
if [ -z "$PYTHON" ]; then
	echo "godotGubbins hooks: Python 3.11 or later is required for the personal-data scan." >&2
	exit 2
fi
