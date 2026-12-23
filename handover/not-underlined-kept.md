kind: fixed
areas: ui, file-format
files: src/text/TextProps.h, src/text/MarkdownIO.cpp, src/text/Styles.cpp, src/ui/TextEditor.cpp
suites: v0403
state: finished

Underline switched off by hand inside a style that underlines (a script's Act Heading, for example) stays off after a Markdown project is saved and opened again; before, the style underlined it again. The Markdown form writes it as text-decoration:none, as Android has done since 0.109.0.
