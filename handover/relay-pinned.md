kind: changed
areas: other
files: packaging/server/install-relay.sh, packaging/server/README.md, tools/security-watch.json
suites: secwatch, syncserver
state: finished

The sync server's install script now installs one pinned iroh-relay version, checked against the SHA-256 the script itself names, instead of taking the newest release from upstream by itself; a newer relay comes only with a newer sync server archive, and the daily security watch follows the pinned version.
