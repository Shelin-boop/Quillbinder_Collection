kind: added
areas: other
files: plugins/importers/web/Html.cpp, plugins/importers/web/Article.cpp
suites: fuzz, deps
state: finished

The web importer's HTML reader is now tested with damaged pages in every test run, as the other readers are, and every reader is fuzzed for a longer time once a week on GitHub.
