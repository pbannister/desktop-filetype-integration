#!/bin/sh
#
# site-state-fetch.sh: gather live state and write it as KEY=value lines to
# the site state file that scripts/site-build.sh substitutes into the pages.
#
# The state file is generated output and must not be edited by hand.
#
# This is a portable template: it captures only git and host facts. A real
# project extends it with the values its dashboard shows, as __KEY__
# placeholders in site.in/dashboard.txt. A placeholder with no value renders
# as "unavailable", so the pages still build on a host where the project is
# not installed.
#
# Convention: a state fetch that reads hardware, systemctl, or the network
# MUST run on the owning host, not on the build host, so the value is measured
# where the service runs (for example `ssh <host> 'make state'`).
#
# Values are sanitized before they are written: $HOME becomes ~ and HTML is
# escaped, because the values land in HTML and the publish gate refuses
# absolute home paths.
#
# Usage: site-state-fetch.sh [OUTPUT_FILE]
# The default OUTPUT_FILE is dataflow.out/site-state.txt relative to the
# repository root.
set -eu

DIRECTORY_SCRIPT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPOSITORY_ROOT=$(CDPATH= cd -- "$DIRECTORY_SCRIPT/.." && pwd)
OUTPUT_FILE=${1:-"$REPOSITORY_ROOT/dataflow.out/site-state.txt"}

# tidy: sanitize one value for publication (home path -> ~, HTML escaped).
tidy() {
    printf '%s' "$1" | sed "s|$HOME|~|g" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g'
}

# symbolic-ref (not rev-parse --abbrev-ref) so a detached HEAD reports
# "unknown" instead of the literal "HEAD".
state_fetched=$(tidy "$(date -Is 2>/dev/null || date)")
state_host=$(tidy "$(hostname 2>/dev/null || echo unknown)")
state_branch=$(tidy "$(git -C "$REPOSITORY_ROOT" symbolic-ref -q --short HEAD 2>/dev/null || echo unknown)")
state_commit=$(tidy "$(git -C "$REPOSITORY_ROOT" rev-parse --short HEAD 2>/dev/null || echo unknown)")


# Catalog and handler state comes from the build report when it exists.
FILE_REPORT="$REPOSITORY_ROOT/dataflow.out/catalog-stats.json"
report_value() {
    [ -f "$FILE_REPORT" ] || return 0
    command -v python3 >/dev/null 2>&1 || return 0
    python3 - "$FILE_REPORT" "$1" 2>/dev/null <<'PYTHON_REPORT'
import json
import sys
report = json.load(open(sys.argv[1], encoding="utf-8"))
value = eval(sys.argv[2], {"__builtins__": {}}, {"report": report})
print(value)
PYTHON_REPORT
}
state_mime_types=$(tidy "$(report_value "report.get('types', '')")")
state_extensions=$(tidy "$(report_value "report.get('extensions', '')")")
state_catalog_applications=$(tidy "$(report_value "report.get('catalog', {}).get('applications', '')")")
state_installed_applications=$(tidy "$(report_value "report.get('installed_applications', '')")")
state_unhandled_types=$(tidy "$(report_value "report.get('unhandled_types', '')")")
DIRECTORY_DATA=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -f "$DIRECTORY_DATA/gnome-filetype-integration/handler-manifest.json" ] \
        && [ -f "$DIRECTORY_DATA/applications/filetype-handler.desktop" ]; then
    state_handler_installed=yes
else
    state_handler_installed=no
fi

mkdir -p "$(dirname "$OUTPUT_FILE")"

cat > "$OUTPUT_FILE" <<EOF
FETCHED=$state_fetched
HOST=$state_host
BRANCH=$state_branch
COMMIT=$state_commit
MIME_TYPES=$state_mime_types
EXTENSIONS=$state_extensions
CATALOG_APPLICATIONS=$state_catalog_applications
INSTALLED_APPLICATIONS=$state_installed_applications
UNHANDLED_TYPES=$state_unhandled_types
HANDLER_INSTALLED=$state_handler_installed
EOF

echo "site-state-fetch: wrote $OUTPUT_FILE"
exit 0
