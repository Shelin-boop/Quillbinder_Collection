"""Offline checks for the two author-facing Windows release pages."""
from html.parser import HTMLParser
from pathlib import Path
import re
import unittest


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.tags = []
        self.feed(path.read_text(encoding="utf-8"))
        self.close()

    def handle_starttag(self, tag, attrs):
        self.tags.append((tag, dict(attrs)))

    def elements(self, tag):
        return [attrs for name, attrs in self.tags if name == tag]


class Distribution(unittest.TestCase):
    def test_download_in_both_languages(self):
        for lang, folder, switch, help_folder in (
            ("en", "docs", ("de", "de/"), "docs"),
            ("de", "docs/de", ("en", "../"), "docs/i18n/de"),
        ):
            with self.subTest(lang=lang):
                page = Page(Path(folder) / "index.html")
                self.assertEqual([x.get("lang") for x in page.elements("html")], [lang])
                self.assertEqual(len(page.elements("h1")), 1)
                self.assertEqual(len(page.elements("h3")), 26)
                self.assertEqual(sum(a.get("class") == "group" for a in page.elements("section")), 7)
                self.assertFalse(page.elements("script"))
                self.assertFalse(page.elements("iframe"))
                self.assertFalse(any(attr.startswith("on") for _, a in page.tags for attr in a))
                links = page.elements("a")
                self.assertIn(switch, [(x.get("hreflang"), x["href"]) for x in links])
                hrefs = [x["href"] for x in links]
                base = "https://github.com/Shelin-boop/Quillbinder_Collection"
                for doc in ("manual.md", "quick-start.md"):
                    target = f"{help_folder}/{doc}"
                    self.assertIn(f"{base}/blob/windows/main/{target}", hrefs)
                    self.assertTrue(Path(target).is_file())
                setup = "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/v0.109.2-windows-beta/Quillbinder-0.109.2-full-beta-windows-x64-setup.exe"
                checksum = "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/v0.109.2-windows-beta/full-setup.sha256"
                self.assertEqual([x for x in hrefs if "/download/" in x], [setup, checksum])
                for href in hrefs:
                    if href in (setup, checksum):
                        continue
                    self.assertTrue(href == switch[1] or href == base or href.startswith(base + "/"))
                    self.assertNotRegex(href.lower(), r"/download/|/latest|\.(exe|zip|qbpkg|apk|appimage)")
                buttons = [(tag, a.get("aria-disabled"), a.get("href")) for tag, a in page.tags if a.get("class") == "download-button"]
                self.assertEqual(buttons, [("a", None, setup)])

    def test_release_template(self):
        text = Path("docs/release-notes-template.md").read_text(encoding="utf-8")
        links = re.findall(r'\]\(([^)]+)\)', text)
        self.assertEqual(links[0], "FULL_INSTALLER_URL")
        self.assertEqual(links.count("FULL_INSTALLER_URL"), 2)
        self.assertEqual(text.count("INSTALLER_SIZE"), 2)
        self.assertEqual(links.count("CHECKSUM_URL"), 1)
        for link in links:
            self.assertNotRegex(link.lower(), r"/download/|/latest|\.(exe|zip|qbpkg|apk|appimage)")
