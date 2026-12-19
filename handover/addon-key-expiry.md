kind: changed
areas: protocol
files: src/core/Signing.cpp, src/core/UpdateCheck.cpp, src/ui/UpdateChecker.cpp, tools/make-package.py, tools/update-feed.py
suites: v0913
state: finished

Add-on key certificates now run out (three years after they are made, at most five; an older certificate two years after it was issued), and the signed update file can name add-on keys that are no longer trusted. A package signed through an expired or revoked add-on key counts as not signed when it is installed; add-ons already installed stay as they are.
