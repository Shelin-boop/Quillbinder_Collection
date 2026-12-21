kind: defect
areas: behavior
files: src/text/TextProps.h, src/text/Styles.cpp, src/text/MarkdownIO.cpp, src/ui/TextEditor.cpp
suites: v0403
state: finished

Text made not underlined by hand inside a style that underlines (such as a script's Act Heading) stays so; before, the style underlined it again after the project was saved and opened. It is kept as not bold and not italic are: a mark on the text, and "text-decoration:none" in the Markdown form.
