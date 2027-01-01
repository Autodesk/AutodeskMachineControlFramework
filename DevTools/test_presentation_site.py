"""Checks for the offline presentation index and Pages packaging."""

from pathlib import Path
import tempfile
import unittest

from presentation_site import assemble, START, END, HOME, COVERAGE


class PresentationSiteTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.output = self.root / "site"
        self.index = self.root / "index.html"
        self.index.write_text(f'<a href="{HOME}"></a><a href="{COVERAGE}"></a>{START}{END}', encoding="utf-8")
        self.deck = self.root / "Travel.html"
        self.source = "Implementation/UnitTest/amc_unittests_travel.cpp"
        self.html = f'''<meta name="amcf-test-group" content="Travel">
<meta name="amcf-group-title" content="Modes &amp; speed">
<meta name="amcf-group-summary" content="Travel settings">
<meta name="amcf-source-path" content="{self.source}">
<a href="../../{self.source}"></a>
<section class="slide" id="Slow" data-description="Speed &lt; 5"></section>'''
        self.deck.write_text(self.html, encoding="utf-8")

    def test_refresh_and_verify(self):
        assemble(self.root, refresh=True)
        assemble(self.root)
        html = self.index.read_text(encoding="utf-8")
        self.assertIn('href="Travel.html#Slow"', html)
        self.assertIn("Speed &lt; 5", html)
        self.assertIn("Modes &amp; speed", html)
        self.assertIn("1 test", html)
        self.deck.write_text(self.html.replace("Slow", "Crawl"), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Stale"):
            assemble(self.root)

    def test_reject_broken_anchors_and_names(self):
        for invalid in [self.html + '<section class="slide" id="Slow" data-description="Duplicate">',
                        self.html.replace('id="Slow"', 'id=""'), self.html.replace('content="Travel"', 'content="Gone"')]:
            with self.subTest(invalid=invalid):
                self.deck.write_text(invalid, encoding="utf-8")
                with self.assertRaises(ValueError):
                    assemble(self.root, refresh=True)

    def test_pages_uses_site_relative_navigation_and_revision_specific_source(self):
        (self.root / "private.txt").write_text("Local notes", encoding="utf-8")
        assemble(self.root, refresh=True)
        revision = "a" * 40
        assemble(self.root, output=self.output, repository="owner/project", revision=revision)
        self.assertEqual({p.name for p in self.output.iterdir()}, {"index.html", "Travel.html"})
        page = (self.output / "index.html").read_text(encoding="utf-8")
        self.assertIn('href="../index.html"', page)
        self.assertIn('href="../coverage/index.html"', page)
        published = (self.output / self.deck.name).read_text(encoding="utf-8")
        self.assertIn(f'href="https://github.com/owner/project/blob/{revision}/{self.source}"', published)
        self.assertEqual(self.deck.read_text(encoding="utf-8"), self.html)


if __name__ == "__main__":
    unittest.main()
