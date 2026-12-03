# Sphinx settings for duality's docs site. docs/docs-site-plan.md; build and preview with
# site/make.py. Pages are Markdown (MyST); reference/ is generated (tools/make_reference.py).

import shutil
import sys
from pathlib import Path

project = "duality"
author = "duality contributors"
copyright = "the duality contributors"

extensions = ["myst_parser"]
source_suffix = {".md": "markdown"}
exclude_patterns = [".venv", "README.md"]

# MyST: ```{directive} fences, ::: fences, heading anchors so page.md#heading links work, and
# {.class} on a block or [text]{.class} on a span (the reference's signature lines).
myst_enable_extensions = ["colon_fence", "deflist", "attrs_block", "attrs_inline"]
myst_heading_anchors = 3

# C++ is the language of every example.
highlight_language = "cpp"
# Code colours from the editor's palette: site/_ext/duality_pygments.py.
sys.path.insert(0, str(Path(__file__).parent / "_ext"))
pygments_style = "duality_pygments.DualityLight"
pygments_dark_style = "duality_pygments.DualityDark"

html_theme = "furo"
html_title = "duality"
html_static_path = ["_static"]
templates_path = ["_templates"]   # sidebar/brand.html: the lockup with a real alt text
html_css_files = ["site.css", "widgets/kit.css"]
# The widget kit (site/widget-kit.md); deferred so it runs once the page is parsed.
html_js_files = [("widgets/kit.js", {"defer": "defer"})]
html_copy_source = False
html_show_sphinx = False

_REPO = Path(__file__).resolve().parent.parent


def _copy_shared_files(app, exception):
    """IBM Plex's web fonts and their licence (_static/fonts/, declared in site.css), copied in
    when a build finishes so git holds one copy. (The reference's node icons need no copying:
    its pages name them in editor/icons/nodes/ as images, which Sphinx copies itself.)"""
    if exception is not None or app.builder.format != "html":
        return
    static = Path(app.outdir) / "_static"
    shutil.copytree(_REPO / "third_party" / "ibm-plex" / "web", static / "fonts", dirs_exist_ok=True)
    shutil.copy2(_REPO / "third_party" / "ibm-plex" / "OFL.txt", static / "fonts" / "OFL.txt")


def setup(app):
    app.connect("build-finished", _copy_shared_files)


# Logo and wordmark as one pixel-art image (docs/media/make_banner.py --lockup light|dark), in place
# of Furo's logo-above-text; the logo alone is the favicon (--logo).
html_favicon = "_static/logo.svg"

# The editor's colours (docs/editor-identity.html): pink is the top screen and marks where you
# are (the sidebar's current page); cyan is the bottom screen and marks links. On light pages
# both are darkened until body text in them reaches 4.5:1. Surfaces are the editor's: white page
# on a lavender-grey sidebar, or its dark greys. More in _static/site.css.
_fonts = {  # IBM Plex, as the editor (site.css declares the faces); system fonts until it loads
    "font-stack": '"IBM Plex Sans", system-ui, -apple-system, "Segoe UI", Roboto, Arial, sans-serif',
    "font-stack--monospace": '"IBM Plex Mono", ui-monospace, "Cascadia Mono", Menlo, Consolas, monospace',
}
html_theme_options = {
    "navigation_with_keys": True,
    "light_logo": "lockup-light.svg",
    "dark_logo": "lockup-dark.svg",
    "sidebar_hide_name": True,
    "light_css_variables": {
        **_fonts,
        "color-brand-primary": "#be2a6f",
        "color-brand-content": "#087a8c",
        "color-brand-visited": "#087a8c",
        "color-foreground-primary": "#1d1b22",
        "color-foreground-secondary": "#5d5868",
        "color-foreground-muted": "#6a6575",
        "color-foreground-border": "#9a95a6",
        "color-background-primary": "#ffffff",
        "color-background-secondary": "#f3f1f6",
        "color-background-hover": "#e4e1ea",
        "color-background-border": "#d6d2de",
        "color-inline-code-background": "#f3f1f6",
        "color-highlighted-background": "#d42f7c22",
        "color-highlight-on-target": "#d42f7c1a",  # the member a link jumped to
    },
    "dark_css_variables": {
        **_fonts,
        "color-brand-primary": "#ff74b0",
        "color-brand-content": "#57d4e5",
        "color-brand-visited": "#57d4e5",
        "color-foreground-primary": "#ebe8f1",
        "color-foreground-secondary": "#b8b3c3",
        "color-foreground-muted": "#a29dae",
        "color-foreground-border": "#6f6a7b",
        "color-background-primary": "#131217",
        "color-background-secondary": "#1b1a20",
        "color-background-hover": "#24222b",
        "color-background-border": "#2f2c37",
        "color-inline-code-background": "#24222b",
        "color-highlighted-background": "#ff74b024",
        "color-highlight-on-target": "#ff74b01f",
    },
}
